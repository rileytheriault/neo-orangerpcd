/** :ms-top-comment
*
* REWRITTEN BY: Riley J. Theriault (she/her)
* EMAIL: rileyjtheriault@gmail.com
*
* FILE ............... src/orange.c
* AUTHOR ............. Martin K. Schröder
* VERSION ............ Not tagged
* DATE ............... 2019-05-26
* GIT ................ https://github.com/mkschreder/orangerpcd
* WEBSITE ............ http://swedishembedded.com
* LICENSE ............ Swedish Embedded Open Source License
*
*          Copyright (C) 2014-2019 Martin Schröder. All rights reserved.
*
* Permission is hereby granted, free of charge, to any person obtaining a copy of
* this software and associated documentation files (the "Software"), to deal in
* the Software without restriction, including without limitation the rights to
* use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
* the Software, and to permit persons to whom the Software is furnished to do so,
* subject to the following conditions:
*
* The above copyright notice and this text, in full, shall be included in all
* copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
* FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
* COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
* IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
* CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
**/

#include <glob.h>
#include <math.h>
#include <stdio.h>
#include <unistd.h>
#include <pthread.h>

#include <uci.h>
#include "../blobpack/blobpack.h"

#include "orange.h"
#include "json_rpc.h"
#include "orange_user.h"

#include "../utils/md5.h"
#include "../utils/string.h"
#include "../utils/hmac_sha256.h"
#include "../utils/internal.h"

#include "../lua/orange_lua.h"
#include "../lua/orange_lua_worker.h"
#include "../utils/random.h"
#include "../utils/totp.h"

#define JUCI_ACL_DIR_PATH "/usr/lib/orange/acl/"
#define ORANGE_SESSION_DEFAULT_TIMEOUT (60 * 5)

static int _orange_user_load_config(struct orange_user * self, const struct uci_section * section, const char * acl_directory) {
	struct uci_element * element = NULL;

	bool totp_enabled = false;
	uint32_t totp_time_step = 0;
	struct orange_string * totp_secret = NULL;

	uci_foreach_element(&section->options, element) {
		const struct uci_option * option = uci_to_option(element);

		if (option->type == UCI_TYPE_LIST && strcmp(option->e.name, "acls") == 0) {
			const struct uci_element * list_item = NULL;
			uci_foreach_element(&option->v.list, list_item) {
				INFO("_orange_user_load_acls: Loading acl '%s' for user %s\n", list_item->name, self->username->ptr);
				orange_user_add_acl(self, list_item->name, strlen(acl_directory) > 0 ? acl_directory : JUCI_ACL_DIR_PATH);
			}
		}

		if (option->type == UCI_TYPE_STRING) {
			if (strcmp(option->e.name, "totp_enabled") == 0 && strcmp(option->v.string, "1") == 0) {
				totp_enabled = true;
			} else if (strcmp(option->e.name, "totp_time_step") == 0) {
				errno = 0;
				const long int val = strtol(option->v.string, NULL, 10);

				if (val == 0 || (errno == ERANGE && (val == LONG_MAX || val == LONG_MIN))) {
					ERROR("_orange_user_load_acls: Failed to load TOTP time step for user %s from UCI config!\n", self->username->ptr);
					return -1;
				}

				totp_time_step = val;
			} else if (strcmp(option->e.name, "totp_secret") == 0) {
				if (orange_string_new(&totp_secret, option->v.string)) {
					ERROR("_orange_user_load_acls: Failed to allocate string for TOTP secret!\n");
					return -1;
				}
			}
		}
	}

	if (totp_enabled) {
		if (totp_secret == NULL) {
			ERROR("_orange_user_load_acls: TOTP secret missing from UCI config!\n");
			return -1;
		}

		if (totp_time_step == 0) {
			ERROR("_orange_user_load_acls: TOTP time step missing from UCI config!\n");
			orange_string_delete(&totp_secret);
			return -1;
		}

		orange_user_add_totp(self, totp_secret, totp_time_step);
	}

	return 0;
}

static bool _cmp_string(const void * left, const void * right) {
	const struct orange_string * left_str = (const struct orange_string *)(left);
	const struct orange_string * right_str = (const struct orange_string *)(right);

	return strcmp(left_str->ptr, right_str->ptr) == 0;
}

static uint64_t _hash_string(const void * key) {
	const struct orange_string * key_str = (struct orange_string *)(key);
	return noncryptographic_hash(key_str->ptr, key_str->len);
}

static int _orange_free_lockouts(const struct orange * self) {
	if (self == NULL || self->authentication_state == NULL || self->authentication_state->lockouts == NULL) {
		ERROR("_orange_free_lockouts: Param is null!\n");
		return -1;
	}

	const struct orange_hashmap * lockouts = self->authentication_state->lockouts;

	ORANGE_HASHMAP_FOR_EACH_NOT_EMPTY(lockouts) {
		struct orange_string * username = ORANGE_HASHMAP_GET_INDEX_KEY(lockouts, i, struct orange_string);

		free(username->ptr);
		username->ptr = NULL;
	}

	if (orange_hashmap_delete(&self->authentication_state->lockouts) != 0) {
		ERROR("_orange_free_lockouts: Failed to delete lockout map!\n");
		return -1;
	}

	return 0;
}

static int _orange_load_users(const struct orange * self) {
	if (self == NULL || self->authentication_state == NULL) {
		ERROR("_orange_load_users: Param is null!\n");
		return -1;
	}

	struct orange_hashmap * lockouts = NULL;

	if (orange_hashmap_new(&lockouts, sizeof(struct orange_string), sizeof(struct orange_lockout), _cmp_string, _hash_string) != 0) {
		ERROR("_orange_allocate_lockouts: Failed to create new lockout hashmap!\n");
		return -1;
	}

	self->authentication_state->lockouts = lockouts;

	static const char * config_name = "orange";
	struct uci_package * package = NULL;

	const struct uci_ptr ptr = { .package = config_name };
	struct uci_context * context = uci_alloc_context();

	if (context == NULL) {
		ERROR("_orange_allocate_lockouts: Failed to allocate new UCI context!\n");
		return -1;
	}

	if (uci_load(context, ptr.package, &package) != UCI_OK || package == NULL) {
		ERROR("_orange_load_users: Could not find config file /etc/config/%s. Not loading any users!\n", config_name);

		uci_free_context(context);

		return -1;
	}

	LOG("_orange_load_users: Loading users from config /etc/config/%s\n", config_name);

	struct uci_element * section_element;

	uci_foreach_element(&package->sections, section_element) {
		const struct uci_section * section = uci_to_section(section_element);

		if (strcmp(section->type, "login") != 0) {
			continue;
		}

		const char * username = section->e.name;

		if (username == NULL) {
			ERROR("_orange_load_users: Username from UCI config is null!\n");

			uci_free_context(context);

			return -1;
		}

		struct orange_string tmp_username_string = { .ptr = strdup(username), .len = strlen(username) };
		if (tmp_username_string.ptr == NULL) {
			ERROR("_orange_load_users: Failed to create new string for username!\n");

			uci_free_context(context);

			return -1;
		}

		size_t lockout_idx = 0;
		if (orange_hashmap_emplace(lockouts, &tmp_username_string, NULL, &lockout_idx) != 0) {
			ERROR("_orange_load_users: Failed to add lockout to hashmap!\n");

			uci_free_context(context);

			return -1;
		}

		struct orange_lockout * lockout = ORANGE_HASHMAP_GET_INDEX_VALUE(lockouts, lockout_idx, struct orange_lockout);

		lockout->failed_attempts = 0;
		lockout->lockout_count = 0;
		lockout->lockout_until = 0;

		struct orange_string * username_string = NULL;
		if (orange_string_new(&username_string, username) != 0) {
			ERROR("_orange_load_users: Failed to create new string for username!\n");

			uci_free_context(context);

			return -1;
		}

		size_t user_idx = 0;
		if (orange_hashmap_emplace(self->users, username_string, NULL, &user_idx) != 0) {
			ERROR("_orange_load_users: Failed to add user to map!\n");

			uci_free_context(context);

			return -1;
		}

		struct orange_user * user = ORANGE_HASHMAP_GET_INDEX_VALUE(self->users, user_idx, struct orange_user);

		if (orange_user_new(username_string, user) != 0) {
			ERROR("_orange_load_users: Failed to create new orange_user for account %s\n", username);

			orange_hashmap_remove(self->users, username_string);
			uci_free_context(context);

			return -1;
		}

		if (_orange_user_load_config(user, section, self->acl_path) != 0) {
			ERROR("_orange_load_users: Failed to load config for user: %s!\n", username);

			orange_hashmap_remove(self->users, username_string);
			uci_free_context(context);

			return -1;
		}

		LOG("_orange_load_users: Loaded user %s from UCI config.\n", username);
	}

	uci_free_context(context);

	return 0;
}

static int _orange_get_lockout(const struct orange_authentication_state * authentication_state, const char * username, struct orange_lockout ** out_lockout) {
	if (authentication_state == NULL || username == NULL || out_lockout == NULL || authentication_state->lockouts == NULL) {
		ERROR("_orange_get_lockout: Param is null!\n");
		return -1;
	}

	TRACE("_orange_get_lockout: Getting lockout state for user %s\n", username);

	const struct orange_string username_string = { .ptr = (char *)(username), .len = strlen(username) };

	size_t lockout_idx = 0;
	if (orange_hashmap_find(authentication_state->lockouts, &username_string, &lockout_idx) != 0) {
		ERROR("_orange_get_lockout: Failed to find lockout tracker for user in lockout tracker map!\n");
		return -1;
	}

	struct orange_lockout * lockout = ORANGE_HASHMAP_GET_INDEX_VALUE(authentication_state->lockouts, lockout_idx, struct orange_lockout);

	if (lockout == NULL) {
		ERROR("_orange_get_lockout: Failed to find lockout tracker for user in lockout tracker map!\n");
		return -1;
	}

	*out_lockout = lockout;

	return 0;
}

static void _prune_sessions(const struct orange * self) {
	ORANGE_HASHMAP_FOR_EACH_NOT_EMPTY(self->sessions) {
		struct orange_session * session = ORANGE_HASHMAP_GET_INDEX_VALUE(self->sessions, i, struct orange_session);

		if (session == NULL) {
			ERROR("_prune_sessions: Null session in list!\n");
			continue;
		}

		bool session_expired = false;
		if (orange_session_expired(session, &session_expired) != 0) {
			ERROR("_prune_sessions: Failed to check if session was expired!\n");
			continue;
		}

		if (session_expired) {
			if (orange_session_delete(session) != 0) {
				ERROR("_prune_sessions: Failed to delete session!\n");
			}
		}
	}
}

static int _get_password_hash(const char * username, const char * shadow_file_path, char ** out_hash, enum orange_shadow_hash_type * out_type) {
	if (username == NULL || shadow_file_path == NULL || out_hash == NULL) {
		ERROR("_get_password_hash: Param is null!\n");
		return -1;
	}

	FILE * shadow_file = fopen(shadow_file_path, "r");
	if (shadow_file == NULL) {
		ERROR("_get_password_hash: Failed to load shadow file from %s\n", shadow_file_path);
		return -1;
	}

	char line[2048];
	char * hash = NULL;

	sha256_explicit_bzero(line, sizeof(line));

	while (fgets(line, sizeof(line), shadow_file) != NULL) {
		line[strcspn(line, "\r\n")] = '\0';

		char * line_copy = strdup(line);
		if (line_copy == NULL) {
			ERROR("_get_password_hash: Failed to strdup line!\n");
			break;
		}

		char * save_ptr = NULL;
		const char * current_user = strtok_r(line_copy, ":", &save_ptr);

		if (current_user != NULL && strcmp(current_user, username) == 0) {
			const char * hash_token = strtok_r(NULL, ":", &save_ptr);
			if (hash_token != NULL) {
				hash = strdup(hash_token);
			}

			sha256_explicit_bzero(line_copy, strlen(line_copy));
			free(line_copy);
			line_copy = NULL;

			break;
		}

		sha256_explicit_bzero(line_copy, strlen(line_copy));
		free(line_copy);
		line_copy = NULL;
	}

	fclose(shadow_file);
	sha256_explicit_bzero(line, sizeof(line));

	if (hash == NULL) {
		ERROR("_get_password_hash: Failed to fetch password hash for user %s from %s!\n", username, shadow_file_path);
		return -1;
	}

	if (strncmp(hash, "$1$", 3) == 0) {
		if (out_type != NULL) {
			*out_type = ORANGE_SHADOW_HASH_TYPE_MD5CRYPT;
		}

		*out_hash = hash;

		return 0;
	}

	if (strncmp(hash, "$5$", 3) == 0) {
		if (out_type != NULL) {
			*out_type = ORANGE_SHADOW_HASH_TYPE_SHA256CRYPT;
		}

		*out_hash = hash;

		return 0;
	}

	if (strncmp(hash, "$6$", 3) == 0) {
		if (out_type != NULL) {
			*out_type = ORANGE_SHADOW_HASH_TYPE_SHA512CRYPT;
		}

		*out_hash = hash;

		return 0;
	}

	sha256_explicit_bzero(hash, strlen(hash));
	free(hash);

	ERROR("_get_password_hash: Password hash for user %s from %s is not in Unix md5crypt, sha256crypt, sha512crypt format (missing $1$, $5$ or $6$)!\n", username, shadow_file_path);

	return -1;
}

static int _get_hash_salt(const char * hash, char * salt_buffer, const size_t salt_buffer_size) {
	if (hash == NULL || salt_buffer == NULL) {
		ERROR("_get_hash_salt: Param was null!\n");
		return -1;
	}

	if (strncmp(hash, "$1$", 3) != 0 && strncmp(hash, "$5$", 3) != 0 && strncmp(hash, "$6$", 3) != 0) {
		ERROR("_get_hash_salt: Password hash not in Unix md5crypt, sha256crypt or sha512crypt format (missing $1$, $5$ or $6$)!\n");
		return -1;
	}

	const char * last_dollar = strrchr(hash, '$');
	if (last_dollar == NULL) {
		ERROR("_get_hash_salt: Last dollar sign not found in hash!\n");
		return -1;
	}

	const char * second_last_dollar = NULL;
	for (const char * p = last_dollar - 1; p >= hash; --p) {
		if (*p == '$') {
			second_last_dollar = p;
			break;
		}
	}

	if (second_last_dollar == NULL) {
		ERROR("_get_hash_salt: Second last dollar sign not found in hash!\n");
		return -1;
	}

	const char * salt_start = second_last_dollar + 1;
	const size_t salt_length = (size_t)(last_dollar - salt_start);

	if (salt_length >= salt_buffer_size) {
		ERROR("_get_hash_salt: Salt length of %zu characters larger than output buffer size of %zu characters!\n", salt_length, salt_buffer_size);
		return -1;
	}

	memcpy(salt_buffer, salt_start, salt_length);
	salt_buffer[salt_length] = '\0';

	return 0;
}

static int _orange_get_salt(struct orange * self, const char * username, char * salt, const uint32_t salt_buf_size, enum orange_shadow_hash_type * hash_type) {
	if (self == NULL || username == NULL || salt == NULL || salt_buf_size == 0 || self->authentication_state == NULL) {
		ERROR("_orange_get_salt: Param is null!\n");
		return -1;
	}

	pthread_mutex_lock(&self->lock);

	const struct orange_string username_string = { .ptr = (char *)(username), .len = strlen(username) };

	size_t lockout_idx = 0;
	if (orange_hashmap_find(self->authentication_state->lockouts, &username_string, &lockout_idx) != 0) {
		LOG("_orange_get_salt: Received login challenge request for user that doesn't exist!\n");

		pthread_mutex_unlock(&self->lock);

		return 1;
	}

	char * hash = NULL;

	if (_get_password_hash(username, ORANGE_SHADOW_FILE, &hash, hash_type) != 0) {
		ERROR("_orange_get_salt: Failed to get password hash for user: %s\n", username);

		pthread_mutex_unlock(&self->lock);

		return -1;
	}

	const int result = _get_hash_salt(hash, salt, salt_buf_size);

	sha256_explicit_bzero(hash, strlen(hash));
	free(hash);

	pthread_mutex_unlock(&self->lock);

	return result;
}

static uint64_t _orange_connection_hash(const char * username, const uint64_t peer_id) {
	return noncryptographic_hash(username, strlen(username)) ^ peer_id;
}

static int _orange_create_challenge(struct orange * self, const char * username, const uint64_t peer_id, struct orange_challenge ** new_challenge) {
	if (self == NULL) {
		ERROR("_orange_create_challenge: Self is null!\n");
		return -1;
	}

	if (self == NULL || username == NULL || new_challenge == NULL || self->authentication_state == NULL || self->authentication_state->challenges == NULL) {
		ERROR("_orange_create_challenge: Param is null!\n");
		return -1;
	}

	pthread_mutex_lock(&self->lock);

	struct orange_hashmap * challenges = self->authentication_state->challenges;

	if (challenges->size >= ORANGE_MAX_PENDING_CHALLENGES) {
		LOG("_orange_create_challenge: Pending login challenge map size reached limit! Clearing all pending login challenges...\n");

		if (orange_hashmap_erase(challenges) != 0) {
			ERROR("_orange_create_challenge: Failed to erase pending challenge map!\n");

			pthread_mutex_unlock(&self->lock);

			return -1;
		}
	}

	const uint64_t challenge_id = _orange_connection_hash(username, peer_id);

	size_t challenge_idx = 0;
	if (orange_hashmap_emplace(challenges, &challenge_id, NULL, &challenge_idx) < 0) {
		ERROR("_orange_create_challenge: Failed to emplace challenge in map!\n");

		pthread_mutex_unlock(&self->lock);

		return -1;
	}

	struct orange_challenge * challenge = ORANGE_HASHMAP_GET_INDEX_VALUE(challenges, challenge_idx, struct orange_challenge);

	if (challenge == NULL) {
		ERROR("_orange_create_challenge: Failed to find challenge slot in map!\n");

		pthread_mutex_unlock(&self->lock);

		return -1;
	}

	if (generate_random_hex(challenge->server_challenge, 32, sizeof(challenge->server_challenge)) != 0) {
		ERROR("_orange_create_challenge: Failed to generate server challenge!\n");

		orange_hashmap_remove_index(challenges, challenge_idx);

		pthread_mutex_unlock(&self->lock);

		return -1;
	}

	challenge->timestamp = (uint64_t)(time(NULL));

	*new_challenge = challenge;

	pthread_mutex_unlock(&self->lock);

	return 0;
}

static int _orange_delete_challenge(const struct orange * self, const uint64_t challenge_id) {
	if (self == NULL || self->authentication_state == NULL || self->authentication_state->challenges == NULL) {
		ERROR("_orange_delete_challenge: Param is null!\n");
		return -1;
	}

	struct orange_hashmap * challenges = self->authentication_state->challenges;

	if (orange_hashmap_remove(challenges, &challenge_id) != 0) {
		ERROR("_orange_delete_challenge: Failed to remove challenge from map!\n");
		return -1;
	}

	return 0;
}

static int _orange_get_challenge(const struct orange * self, const uint64_t challenge_id, struct orange_challenge ** challenge_out) {
	if (self == NULL || challenge_out == NULL || self->authentication_state == NULL || self->authentication_state->challenges == NULL) {
		ERROR("orange_get_challenge: Param is null!\n");
		return -1;
	}

	struct orange_hashmap * challenges = self->authentication_state->challenges;

	size_t challenge_idx = 0;

	if (orange_hashmap_find(challenges, &challenge_id, &challenge_idx) != 0) {
		return 1;
	}

	struct orange_challenge * challenge = ORANGE_HASHMAP_GET_INDEX_VALUE(challenges, challenge_idx, struct orange_challenge);

	if (challenge == NULL) {
		ERROR("_orange_get_challenge: Challenge is null!\n");
		return -1;
	}

	const uint64_t current_timestamp = (uint64_t)(time(NULL));
	if (challenge->timestamp + ORANGE_CHALLENGE_EXPIRATION_TIME <= current_timestamp) {
		LOG("_orange_get_challenge: Login attempted with expired challenge!\n");


		if (orange_hashmap_remove_index(challenges, challenge_idx) != 0) {
			ERROR("_orange_get_challenge: Failed to delete expired challenge!\n");
			return -1;
		}

		return 1;
	}

	*challenge_out = challenge;

	return 0;
}

static int _try_auth_hmac_sha256(const char * username, const char * client_response, const char * client_challenge,
	const char * server_challenge, bool * auth_success, char * server_response, const size_t server_response_buf_size) {

	if (username == NULL || client_response == NULL || client_challenge == NULL || server_challenge == NULL
		|| auth_success == NULL || server_response == NULL) {

		ERROR("_try_auth_hmac_sha256: Param is null!\n");
		return -1;
	}

	if (server_response_buf_size < SHA256_HASH_SIZE * 2 + 1) {
		ERROR("_try_auth_hmac_sha256: Server response buffer too small!\n");
		return -1;
	}

	char * hash = NULL;
	if (_get_password_hash(username, ORANGE_SHADOW_FILE, &hash, NULL) != 0) {
		ERROR("_try_auth_hmac_sha256: Failed to fetch password hash for user %s from %s!\n", username, ORANGE_SHADOW_FILE);
		return -1;
	}

	const size_t hash_length = strlen(hash);

	struct hmac_sha256_context context;

	hmac_sha256_init(&context, hash, hash_length);
	hmac_sha256_update(&context, server_challenge, strlen(server_challenge));

	uint8_t digest[SHA256_HASH_SIZE];
	hmac_sha256_digest(&context, digest);

	char expected_response[sizeof(digest) * 2 + 1] = { 0 };
	for (uint32_t i = 0; i < sizeof(digest); ++i) {
		snprintf(expected_response + (i << 1), 3, "%02x", digest[i]);
	}
	sha256_explicit_bzero(digest, sizeof(digest));

	*auth_success = strncmp(expected_response, client_response, SHA256_HASH_SIZE * 2) == 0;
	sha256_explicit_bzero(expected_response, sizeof(expected_response));

	hmac_sha256_init(&context, hash, hash_length);

	sha256_explicit_bzero(hash, hash_length);
	free(hash);

	hmac_sha256_update(&context, client_challenge, strlen(client_challenge));
	hmac_sha256_digest(&context, digest);

	for (uint32_t i = 0; i < sizeof(digest); ++i) {
		snprintf(server_response + (i << 1), 3, "%02x", digest[i]);
	}
	sha256_explicit_bzero(digest, sizeof(digest));

	return 0;
}

#if ORANGE_ALLOW_MD5_AUTHENTICATION
static int _try_auth_md5(const char * username, const char * client_response, const char * client_challenge,
	const char * server_challenge, bool * auth_success) {
	if (username == NULL || client_response == NULL || client_challenge == NULL || server_challenge == NULL || auth_success == NULL) {
		ERROR("_try_auth_md5: Param is null!\n");
		return -1;
	}

	char * hash = NULL;
	if (_get_password_hash(username, ORANGE_SHADOW_FILE, &hash, NULL) != 0) {
		ERROR("_try_auth_md5: Failed to fetch password hash for user %s from %s!\n", username, ORANGE_SHADOW_FILE);
		return -1;
	}

	const size_t hash_length = strlen(hash);

	struct md5_context context;
	md5_init(&context);

	md5_update(&context, client_challenge, strlen(client_challenge));
	md5_update(&context, server_challenge, strlen(server_challenge));
	md5_update(&context, hash, hash_length);

	md5_explicit_bzero(hash, hash_length);
	free(hash);

	uint8_t digest[MD5_HASH_SIZE];
	md5_digest(&context, digest);

	char expected_response[sizeof(digest) * 2 + 1] = { 0 };
	for (uint32_t i = 0; i < sizeof(digest); ++i) {
		snprintf(expected_response + (i << 1), 3, "%02x", digest[i]);
	}

	md5_explicit_bzero(digest, sizeof(digest));

	*auth_success = strncmp(expected_response, client_response, MD5_HASH_SIZE * 2) == 0;
	md5_explicit_bzero(expected_response, sizeof(expected_response));

	return 0;
}
#endif

static int _try_auth_totp(const struct orange_user * user, const char * totp_response, const char * server_challenge, bool * auth_success) {
	if (user == NULL || server_challenge == NULL || auth_success == NULL) {
		ERROR("_try_auth_totp: Param is null!\n");
		return -1;
	}

	char garbage[SHA256_HASH_SIZE * 2 + 1];
	memset(garbage, (int)('A'), sizeof(garbage));
	garbage[SHA256_HASH_SIZE * 2] = '\0';

	char expected_totp[32] = { 0 };

	uint8_t secret_bytes[128] = { 0 };
	size_t secret_size = sizeof(secret_bytes);

	uint8_t digest[SHA256_HASH_SIZE];
	char expected_response[sizeof(digest) * 2 + 1] = { 0 };

	if (user->has_totp && totp_response != NULL) {
		if (totp_base32_to_bytes(user->totp_secret->ptr, secret_bytes, &secret_size) != 0) {
			ERROR("_try_auth_totp: Failed to convert TOTP secret to raw bytes!\n");
			sha256_explicit_bzero(secret_bytes, sizeof(secret_bytes));
			return -1;
		}

		if (totp_generate_hmac_sha1(secret_bytes, secret_size, user->totp_time_step, 6, expected_totp, sizeof(expected_totp)) != 0) {
			ERROR("_try_auth_totp: Failed to generate expected TOTP!\n");
			sha256_explicit_bzero(secret_bytes, sizeof(secret_bytes));
			return -1;
		}

		sha256_explicit_bzero(secret_bytes, sizeof(secret_bytes));

		struct hmac_sha256_context context;
		hmac_sha256_init(&context, expected_totp, strlen(expected_totp));
		hmac_sha256_update(&context, server_challenge, strlen(server_challenge));

		hmac_sha256_digest(&context, digest);

		sha256_explicit_bzero(expected_totp, sizeof(expected_totp));

		for (uint32_t i = 0; i < sizeof(digest); ++i) {
			snprintf(expected_response + (i << 1), 3, "%02x", digest[i]);
		}

		sha256_explicit_bzero(digest, sizeof(digest));

		*auth_success = strncmp(expected_response, totp_response, SHA256_HASH_SIZE * 2) == 0;
		sha256_explicit_bzero(expected_response, sizeof(expected_response));

		return 0;
	}

	totp_base32_to_bytes("AAAAAAAAAAAAAAAA", secret_bytes, &secret_size);

	totp_generate_hmac_sha1(secret_bytes, 10, 30, 6, expected_totp, sizeof(expected_totp));

	sha256_explicit_bzero(secret_bytes, sizeof(secret_bytes));

	struct hmac_sha256_context context;
	hmac_sha256_init(&context, garbage, 6);
	hmac_sha256_update(&context, server_challenge, strlen(server_challenge));
	hmac_sha256_digest(&context, digest);

	sha256_explicit_bzero(expected_totp, sizeof(expected_totp));

	for (uint32_t i = 0; i < sizeof(digest); ++i) {
		snprintf(expected_response + (i << 1), 3, "%02x", digest[i]);
	}

	sha256_explicit_bzero(digest, sizeof(digest));

	expected_response[0] = strncmp(expected_response, garbage, SHA256_HASH_SIZE * 2);
	sha256_explicit_bzero(expected_response, sizeof(expected_response));

	*auth_success = !user->has_totp;

	return 0;
}

static int _fake_try_auth(const struct orange * self, const uint8_t * username_digest, const char * client_response,
	const char * client_challenge, const char * totp_response) {

	char garbage[128];
	memset(garbage, (int)('A'), sizeof(garbage));
	garbage[127] = '\0';

	size_t hash_length = 0;
	switch (username_digest[0] % 3) {
		case 0: {
			hash_length = 3 + 8 + 1 + 22;
			break;
		}
		case 1: {
			hash_length = 3 + 8 + 1 + 43;
			break;
		}
		case 2: {
			hash_length = 3 + 8 + 1 + 86;
			break;
		}
		default: {
			hash_length = 3 + 8 + 1 + 43;
			break;
		}
	}

	uint8_t digest[SHA256_HASH_SIZE];
	char expected_response[sizeof(digest) * 2 + 1] = { 0 };

#if ORANGE_ALLOW_MD5_AUTHENTICATION
	if (strlen(client_response) == MD5_HASH_SIZE * 2) {
		struct md5_context context;
		md5_init(&context);

		md5_update(&context, client_challenge, strlen(client_challenge));
		md5_update(&context, garbage, ORANGE_SERVER_CHALLENGE_LENGTH);
		md5_update(&context, garbage, hash_length);

		md5_digest(&context, digest);

		for (uint32_t i = 0; i < MD5_HASH_SIZE; ++i) {
			snprintf(expected_response + (i << 1), 3, "%02x", digest[i]);
		}
		md5_explicit_bzero(digest, MD5_HASH_SIZE);

		expected_response[0] = strncmp(expected_response, client_response, MD5_HASH_SIZE * 2);
		md5_explicit_bzero(expected_response, MD5_HASH_SIZE * 2 + 1);
	} else {
#endif
		struct hmac_sha256_context context;
		hmac_sha256_init(&context, garbage, hash_length);
		hmac_sha256_update(&context, garbage, ORANGE_SERVER_CHALLENGE_LENGTH);
		hmac_sha256_digest(&context, digest);

		for (uint32_t i = 0; i < SHA256_HASH_SIZE; ++i) {
			snprintf(expected_response + (i << 1), 3, "%02x", digest[i]);
		}
		sha256_explicit_bzero(digest, SHA256_HASH_SIZE);

		expected_response[0] = strncmp(expected_response, client_response, SHA256_HASH_SIZE * 2);
		sha256_explicit_bzero(expected_response, SHA256_HASH_SIZE * 2 + 1);
#if ORANGE_ALLOW_MD5_AUTHENTICATION
	}
#endif

	uint8_t secret_bytes[128] = { 0 };
	size_t secret_size = sizeof(secret_bytes);
	totp_base32_to_bytes("AAAAAAAAAAAAAAAA", secret_bytes, &secret_size);

	char expected_totp[32] = { 0 };
	totp_generate_hmac_sha1(secret_bytes, 10, 30, 6, expected_totp, sizeof(expected_totp));

	sha256_explicit_bzero(secret_bytes, sizeof(secret_bytes));

	struct hmac_sha256_context context;
	hmac_sha256_init(&context, garbage, 6);
	hmac_sha256_update(&context, garbage, ORANGE_SERVER_CHALLENGE_LENGTH);
	hmac_sha256_digest(&context, digest);

	sha256_explicit_bzero(expected_totp, sizeof(expected_totp));

	for (uint32_t i = 0; i < SHA256_HASH_SIZE; ++i) {
		snprintf(expected_response + (i << 1), 3, "%02x", digest[i]);
	}
	sha256_explicit_bzero(digest, SHA256_HASH_SIZE);

	expected_response[0] = strncmp(expected_response, garbage, SHA256_HASH_SIZE * 2);
	sha256_explicit_bzero(expected_response, SHA256_HASH_SIZE * 2 + 1);

	return 0;
}

static bool _orange_cmp_challenge_id(const void * left, const void * right) {
	return (*(uint64_t *)(left)) == (*(uint64_t *)(right));
}

static uint64_t _orange_hash_challenge_id(const void * ptr) {
	return noncryptographic_hash(ptr, sizeof(uint64_t));
}

struct orange * orange_new(const char * plugin_path, const char * acl_path) {
	if (plugin_path == NULL || acl_path == NULL) {
		ERROR("orange_new: Param is null!\n");
		return NULL;
	}

	LOG("orange_new: Creating new orangerpc state...\n");

	struct orange * self = calloc(1, sizeof(struct orange));
	if (self == NULL) {
		ERROR("orange_new: Failed to allocate new orangerpc state!\n");
		return NULL;
	}

	self->plugin_path = strdup(plugin_path);
	if (self->plugin_path == NULL) {
		ERROR("orange_new: Failed to strdup plugin path!\n");

		free(self);

		return NULL;
	}

	self->acl_path = strdup(acl_path);
	if (self->acl_path == NULL) {
		ERROR("orange_new: Failed to strdup acl path!\n");

		free(self->plugin_path);
		free(self);

		return NULL;
	}

	struct orange_hashmap * users = NULL;
	if (orange_hashmap_new(&users, sizeof(struct orange_string), sizeof(struct orange_user), _cmp_string, _hash_string) != 0) {
		ERROR("orange_new: Failed to create new user map!\n");

		free(self->acl_path);
		free(self->plugin_path);
		free(self);

		return NULL;
	}

	struct orange_hashmap * sessions = NULL;
	if (orange_hashmap_new(&sessions, sizeof(struct orange_string), sizeof(struct orange_session), _cmp_string, _hash_string) != 0) {
		ERROR("orange_new: Failed to create new session map!\n");

		orange_hashmap_delete(&users);
		free(self->acl_path);
		free(self->plugin_path);
		free(self);

		return NULL;
	}

	self->users = users;
	self->sessions = sessions;

	LOG("orange_new: Creating new authentication state...\n");

	self->authentication_state = calloc(1, sizeof(struct orange_authentication_state));
	if (self->authentication_state == NULL) {
		ERROR("orange_new: Failed to allocate new authentication state!\n");

		orange_hashmap_delete(&sessions);
		orange_hashmap_delete(&users);
		free(self->acl_path);
		free(self->plugin_path);
		free(self);

		return NULL;
	}

	if (generate_random_bytes(self->authentication_state->server_seed, sizeof(self->authentication_state->server_seed)) != 0) {
		ERROR("orange_new: Failed to generate server seed!\n");

		orange_hashmap_delete(&sessions);
		orange_hashmap_delete(&users);
		free(self->acl_path);
		free(self->plugin_path);
		free(self);

		return NULL;
	}

	struct orange_hashmap * challenges = NULL;
	if (orange_hashmap_new(&challenges, sizeof(uint64_t), sizeof(struct orange_challenge), _orange_cmp_challenge_id, _orange_hash_challenge_id) != 0) {
		ERROR("orange_new: Failed to create new hashmap for login challenges!\n");

		free(self->authentication_state);
		orange_hashmap_delete(&sessions);
		orange_hashmap_delete(&users);
		free(self->acl_path);
		free(self->plugin_path);
		free(self);

		return NULL;
	}

	self->authentication_state->challenges = challenges;

	LOG("orange_new: Loading users...\n");

	if (_orange_load_users(self) != 0) {
		ERROR("orange_new: Failed to load users!\n");

		orange_hashmap_delete(&self->authentication_state->challenges);
		free(self->authentication_state);
		orange_hashmap_delete(&sessions);
		orange_hashmap_delete(&users);
		free(self->acl_path);
		free(self->plugin_path);
		free(self);

		return NULL;
	}

	pthread_mutex_init(&self->lock, NULL);

	self->lua_worker = NULL;

	return self; 
}

int orange_init_lua_worker(struct orange * self, orange_server_t websocker_server) {
	if (self == NULL) {
		ERROR("orange_init_lua_worker: Self is null!\n");
		return -1;
	}

	if (orange_lua_worker_init(&self->lua_worker, websocker_server, self->plugin_path) != 0) {
		ERROR("orange_init_lua_worker: Failed to initialize lua worker!\n");
		return -1;
	}

	LOG("orange_init_lua_worker: Initialized deferred lua task worker thread\n");

	return 0;
}

void orange_delete(struct orange ** _self) {
	LOG("orange_delete: Cleaning up orangerpcd state...\n");

	struct orange * self = *_self;

	LOG("orange_delete: Cleaning up %zu active sessions...\n", self->sessions->size);

	ORANGE_HASHMAP_FOR_EACH_NOT_EMPTY(self->sessions) {
		struct orange_session * session = ORANGE_HASHMAP_GET_INDEX_VALUE(self->sessions, i, struct orange_session);
		if (orange_session_delete(session) != 0) {
			ERROR("orange_delete: Failed to delete session!\n");
		}
	}

	if (orange_hashmap_delete(&self->sessions) != 0) {
		ERROR("orange_delete: Failed to delete session map!\n");
	}

	LOG("orange_delete: Cleaning up %zu users...\n", self->users->size);

	ORANGE_HASHMAP_FOR_EACH_NOT_EMPTY(self->users) {
		struct orange_user * user = ORANGE_HASHMAP_GET_INDEX_VALUE(self->users, i, struct orange_user);
		if (orange_user_delete(user) != 0) {
			ERROR("orange_delete: Failed to delete user!\n");
		}
	}

	if (orange_hashmap_delete(&self->users) != 0) {
		ERROR("orange_delete: Failed to delete user map!\n");
	}

	LOG("orange_delete: Cleaning up deferred lua call thread...\n");

	if (orange_lua_worker_delete(&self->lua_worker) != 0) {
		ERROR("orange_delete: Failed to delete lua worker!\n");
	}

	free(self->plugin_path);
	self->plugin_path = NULL;

	free(self->acl_path);
	self->acl_path = NULL;

	pthread_mutex_destroy(&self->lock);

	LOG("orange_delete: Cleaning up authentication state...\n");

	if (self->authentication_state != NULL) {
		LOG("orange_delete: Cleaning up %zu pending challenges...\n", self->authentication_state->challenges->size);

		if (orange_hashmap_delete(&self->authentication_state->challenges) != 0) {
			ERROR("orange_delete: Failed to delete pending challenge map!\n");
		}

		LOG("orange_delete: Cleaning up lockouts for %zu users...\n", self->authentication_state->lockouts->size);

		if (_orange_free_lockouts(self) != 0) {
			ERROR("orange_delete: Failed to free lockouts!\n");
		}

		free(self->authentication_state);
		self->authentication_state = NULL;
	}

	free(self);
	_self = NULL;

	LOG("orange_delete: Successfully cleaned up orangerpc state.\n");
}

int orange_challenge(struct orange * self, const char * username, const uint64_t peer_id, struct orange_blob * response_buffer) {
	if (response_buffer == NULL) {
		ERROR("orange_challenge: Response buffer is null!\n");
		return -1;
	}

	if (self == NULL || username == NULL) {
		ERROR("orange_challenge: Param is null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	char salt[32] = { 0 };
	enum orange_shadow_hash_type hash_type = 0;

	struct hmac_sha256_context hmac_context;
	hmac_sha256_init(&hmac_context, self->authentication_state->server_seed, sizeof(self->authentication_state->server_seed));
	hmac_sha256_update(&hmac_context, username, strlen(username));

	uint8_t digest[SHA256_HASH_SIZE];
	hmac_sha256_digest(&hmac_context, digest);

	if (_orange_get_salt(self, username, salt, sizeof(salt), &hash_type) != 0) {
		sha256_explicit_bzero(salt, sizeof(salt));

		const char * hash_type_str = NULL;
		size_t salt_len = 16;

		switch (digest[0] % 3) {
			case 0: {
				hash_type_str = "md5crypt";
				salt_len = 8;
				break;
			}
			case 1: {
				hash_type_str = "sha256crypt";
				salt_len = 16;
				break;
			}
			case 2: {
				hash_type_str = "sha512crypt";
				salt_len = 16;
				break;
			}
			default: {
				hash_type_str = "sha256crypt";
				salt_len = 16;
				break;
			}
		}

		for (size_t i = 0; i < salt_len; ++i) {
			const char salt_charset[] = "./0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
			salt[i] = salt_charset[digest[i + 1] & 0x3f];
		}

		char challenge[65] = { 0 };
		if (generate_random_hex(challenge, 32, sizeof(challenge)) != 0) {
			orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);
			return -1;
		}

		orange_blob_put_string(response_buffer, "result");
		const orange_blob_offset_t challenge_result_table = orange_blob_open_table(response_buffer);

		orange_blob_put_string(response_buffer, "token");
		orange_blob_put_string(response_buffer, challenge);

		orange_blob_put_string(response_buffer, "salt");
		orange_blob_put_string(response_buffer, salt);

		orange_blob_put_string(response_buffer, "hash_type");
		orange_blob_put_string(response_buffer, hash_type_str);

		orange_blob_close_table(response_buffer, challenge_result_table);

		return 0;
	}

	struct orange_challenge * challenge = NULL;
	if (_orange_create_challenge(self, username, peer_id, &challenge) != 0) {
		ERROR("orange_challenge: Failed to create challenge for user %s!\n", username);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	orange_blob_put_string(response_buffer, "result");
	const orange_blob_offset_t challenge_result_table = orange_blob_open_table(response_buffer);

	orange_blob_put_string(response_buffer, "token");
	orange_blob_put_string(response_buffer, challenge->server_challenge);

	orange_blob_put_string(response_buffer, "salt");
	orange_blob_put_string(response_buffer, salt);

	sha256_explicit_bzero(salt, sizeof(salt));

	orange_blob_put_string(response_buffer, "hash_type");

	if (hash_type == ORANGE_SHADOW_HASH_TYPE_MD5CRYPT) {
		orange_blob_put_string(response_buffer, "md5crypt");
	} else if (hash_type == ORANGE_SHADOW_HASH_TYPE_SHA256CRYPT) {
		orange_blob_put_string(response_buffer, "sha256crypt");
	} else if (hash_type == ORANGE_SHADOW_HASH_TYPE_SHA512CRYPT) {
		orange_blob_put_string(response_buffer, "sha512crypt");
	} else {
		orange_blob_put_string(response_buffer, "unknown");
	}

	orange_blob_close_table(response_buffer, challenge_result_table);

	return 0;
}

int orange_login(struct orange * self, const char * username, const char * client_response, const char * client_challenge,
	const char * totp_response, const uint64_t peer_id, struct orange_blob * response_buffer) {

	if (response_buffer == NULL) {
		ERROR("orange_login: Response buffer is null!\n");
		return -1;
	}

	if (self == NULL || username == NULL || client_response == NULL || client_challenge == NULL) {
		ERROR("orange_login: Param is null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	pthread_mutex_lock(&self->lock);

	struct hmac_sha256_context hmac_context;
	hmac_sha256_init(&hmac_context, self->authentication_state->server_seed, sizeof(self->authentication_state->server_seed));
	hmac_sha256_update(&hmac_context, username, strlen(username));

	uint8_t username_digest[SHA256_HASH_SIZE];
	hmac_sha256_digest(&hmac_context, username_digest);

	struct orange_lockout * lockout = NULL;

	if (_orange_get_lockout(self->authentication_state, username, &lockout) != 0) {
		LOG("orange_login: Login attempted for non-existant user!!\n");

		_fake_try_auth(self, username_digest, client_response, client_challenge, totp_response);

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_ACCESS_DENIED);

		return 0;
	}

	const uint64_t current_timestamp = (uint64_t)(time(NULL));
	if (lockout->lockout_until > current_timestamp) {
		const uint64_t lockout_seconds = lockout->lockout_until - current_timestamp;

		LOG("orange_login: Blocked login attempt for %s. Currently locked out for %llu seconds.\n", username, lockout_seconds);

		_fake_try_auth(self, username_digest, client_response, client_challenge, totp_response);

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_ACCESS_DENIED);

		return 0;
	}

	const struct orange_string username_string = { .ptr = (char *)(username), .len = strlen(username) };

	size_t user_index = 0;
	if (orange_hashmap_find(self->users, &username_string, &user_index) != 0) {
		ERROR("orange_login: User %s not found in map!\n", username);

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	struct orange_user * user = ORANGE_HASHMAP_GET_INDEX_VALUE(self->users, user_index, struct orange_user);

	if (user == NULL) {
		ERROR("orange_login: User is null!\n");

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	TRACE("orange_login: Trying authentication for user: %s\n", username);

	const uint64_t challenge_id = _orange_connection_hash(username, peer_id);

	struct orange_challenge * challenge = NULL;

	if (_orange_get_challenge(self, challenge_id, &challenge) != 0) {
		ERROR("orange_login: Failed to find pending challenge for user %s\n", username);

		_fake_try_auth(self, username_digest, client_response, client_challenge, totp_response);

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_ACCESS_DENIED);

		return 0;
	}

	bool auth_success = false;
	char server_response[SHA256_HASH_SIZE * 2 + 1] = { 0 };

#if ORANGE_ALLOW_MD5_AUTHENTICATION
	const size_t response_length = strlen(client_response);
	const bool is_md5 = response_length == MD5_HASH_SIZE * 2;

	if (is_md5) {
		if (_try_auth_md5(username, client_response, client_challenge, challenge->server_challenge, &auth_success) != 0) {
			ERROR("orange_login: Failed to try MD5 authentication for user %s!\n", username);

			pthread_mutex_unlock(&self->lock);

			orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

			return -1;
		}
	} else {
#endif
		if (_try_auth_hmac_sha256(username, client_response, client_challenge, challenge->server_challenge, &auth_success,
			server_response, sizeof(server_response)) != 0) {
			ERROR("orange_login: Failed to try HMAC-SHA-256 authentication for user %s!\n", username);

			pthread_mutex_unlock(&self->lock);

			orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

			return -1;
		}
#if ORANGE_ALLOW_MD5_AUTHENTICATION
	}
#endif

	bool totp_success = false;
	if (_try_auth_totp(user, totp_response, challenge->server_challenge, &totp_success) != 0) {
		ERROR("orange_login: Failed to try TOTP authentication for user %s!\n", username);

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	if (_orange_delete_challenge(self, challenge_id) != 0) {
		ERROR("orange_login: Failed to delete pending challenge for user %s!\n", username);

		sha256_explicit_bzero(server_response, sizeof(server_response));

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	if (auth_success && totp_success) {
		LOG("orange_login: Login success for user %s\n", username);

		lockout->failed_attempts = 0;
		lockout->lockout_count = 0;

		_prune_sessions(self);

		const struct orange_string sid = { .ptr = calloc(1, 65), .len = 64 };
		if (sid.ptr == NULL || generate_random_hex(sid.ptr, 32, 65)) {
			ERROR("orange_login: Failed to create new session ID for user %s\n", username);

			sha256_explicit_bzero(server_response, sizeof(server_response));

			pthread_mutex_unlock(&self->lock);

			orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

			return -1;
		}

		size_t session_idx = 0;
		if (orange_hashmap_emplace(self->sessions, &sid, NULL, &session_idx) != 0) {
			ERROR("orange_login: Failed to add new new session to map!\n", username);

			sha256_explicit_bzero(server_response, sizeof(server_response));

			pthread_mutex_unlock(&self->lock);

			orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

			return -1;
		}

		struct orange_session * session = ORANGE_HASHMAP_GET_INDEX_VALUE(self->sessions, session_idx, struct orange_session);

		if (orange_session_new(user, ORANGE_SESSION_DEFAULT_TIMEOUT, session, &sid) != 0) {
			ERROR("orange_login: Failed to create new session for user %s\n", username);

			sha256_explicit_bzero(server_response, sizeof(server_response));

			pthread_mutex_unlock(&self->lock);

			orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

			return -1;
		}

		orange_blob_put_string(response_buffer, "result");
		const orange_blob_offset_t result_table = orange_blob_open_table(response_buffer);

		orange_blob_put_string(response_buffer, "success");
		orange_blob_put_string(response_buffer, session->sid.ptr);

#if ORANGE_ALLOW_MD5_AUTHENTICATION
		if (!is_md5) {
#endif
			orange_blob_put_string(response_buffer, "server_response");
			orange_blob_put_string(response_buffer, server_response);

			sha256_explicit_bzero(response_buffer, sizeof(response_buffer));
#if ORANGE_ALLOW_MD5_AUTHENTICATION
		}
#endif

		orange_blob_close_table(response_buffer, result_table);

		pthread_mutex_unlock(&self->lock);

		return 0;
	}

	LOG("orange_login: Login failed for %s! Attempt %u/5 before lockout.\n", username, lockout->failed_attempts + 1);

	if ((lockout->failed_attempts += 1) >= 5) {
		lockout->failed_attempts = 0;
		lockout->lockout_count += 1;

		if (lockout->lockout_count < 100) {
			const uint64_t lockout_time = ORANGE_LOCKOUT_BASE_TIME * pow(lockout->lockout_count, 2);
			lockout->lockout_until = current_timestamp + lockout_time;

			LOG("orange_login: User %s locked out for %llu seconds due to repeated failed login attempts.\n", username, lockout_time);
		} else {
			lockout->lockout_until = (uint64_t)(-1);

			LOG("orange_login: User %s permanently locked out due to repeated failed login attempts.\n", username);
		}
	}

	pthread_mutex_unlock(&self->lock);

	orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_ACCESS_DENIED);

	return 0;
}

int orange_logout(struct orange * self, const char * sid, struct orange_blob * response_buffer) {
	if (response_buffer == NULL) {
		ERROR("orange_logout: Response buffer is null!\n");
		return -1;
	}

	if (self == NULL || sid == NULL) {
		ERROR("orange_logout: Param is null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	pthread_mutex_lock(&self->lock);

	const struct orange_string sid_string = { .ptr = (char *)(sid), .len = strlen(sid) };

	size_t session_idx = 0;
	if (orange_hashmap_find(self->sessions, &sid_string, &session_idx) != 0) {
		ERROR("orange_logout: Can't find session!\n");

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	struct orange_session * session = ORANGE_HASHMAP_GET_INDEX_VALUE(self->sessions, session_idx, struct orange_session);

	if (orange_session_delete(session) != 0) {
		ERROR("orange_logout: Failed to delete session!\n");

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	if (orange_hashmap_remove_index(self->sessions, session_idx) != 0) {
		ERROR("orange_logout: Failed to remove session from map!\n");

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	pthread_mutex_unlock(&self->lock);

	orange_blob_put_string(response_buffer, "result");
	const orange_blob_offset_t result_table = orange_blob_open_table(response_buffer);

	orange_blob_put_string(response_buffer, "success");
	orange_blob_put_string(response_buffer, "VALID");

	orange_blob_close_table(response_buffer, result_table);

	return 0; 
}

int orange_call(struct orange * self, const char * sid, const char * object, const char * method, const struct orange_blob_field * args, struct orange_jsonrpc_response * jsonrpc_response) {
	if (jsonrpc_response == NULL || jsonrpc_response->message == NULL) {
		ERROR("orange_call: Response buffer is null!\n");
		return -1;
	}

	struct orange_blob * response_buffer = &jsonrpc_response->message->buf;

	if (self == NULL || sid == NULL || object == NULL || method == NULL || args == NULL) {
		ERROR("orange_call: Param is null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	pthread_mutex_lock(&self->lock);

	const struct orange_string sid_string = { .ptr = (char *)(sid), .len = strlen(sid) };

	size_t session_idx = 0;
	if (orange_hashmap_find(self->sessions, &sid_string, &session_idx) != 0) {
		DEBUG("orange_call: Could not find session for request!\n");

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_NOT_LOGGED_IN);

		return 0;
	}

	struct orange_session * session = ORANGE_HASHMAP_GET_INDEX_VALUE(self->sessions, session_idx, struct orange_session);

	bool expired = false;
	if (orange_session_expired(session, &expired) != 0) {
		ERROR("orange_call: Failed to check if session is expired!\n");

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	if (expired) {
		DEBUG("orange_call: Session expired!\n");

		if (orange_session_delete(session) != 0) {
			ERROR("orange_call: Failed to delete expired session!\n");

			pthread_mutex_unlock(&self->lock);

			orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

			return -1;
		}

		if (orange_hashmap_remove_index(self->sessions, session_idx) != 0) {
			ERROR("orange_call: Failed to remove expired session from map!\n");

			pthread_mutex_unlock(&self->lock);

			orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

			return -1;
		}

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_SESSION_EXPIRED);

		pthread_mutex_unlock(&self->lock);
		return 0;
	}

	if (strcmp(object, "/juci/ping") == 0) {
		orange_blob_put_string(response_buffer, "result");
		const orange_blob_offset_t table = orange_blob_open_table(response_buffer);

		orange_blob_put_string(response_buffer, "live");
		orange_blob_put_u8(response_buffer, 1);

		orange_blob_close_table(response_buffer, table);

		pthread_mutex_unlock(&self->lock);
		return 0;
	}

	bool session_has_rpc_execute = false;
	bool session_has_ubus_execute = false;

	if (orange_session_access(session, "rpc", object, method, "x", &session_has_rpc_execute) != 0) {
		ERROR("orange_call: Failed to check if session has RPC execute permissions for method %s in object %s!\n", method, object);

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	if (orange_session_access(session, "ubus", object, method, "x", &session_has_ubus_execute) != 0) {
		ERROR("orange_call: Failed to check if session has UBUS execute permissions for method %s in object %s!\n", method, object);

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	if (!session_has_rpc_execute && !session_has_ubus_execute) {
		ERROR("orange_call: User %s does not have permission to execute rpc call to method %s from object %s!\n", session->user->username->ptr, object, method);

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_PERMISSION_DENIED);

		return 0;
	}

	pthread_mutex_unlock(&self->lock);

	struct orange_blob * args_blob = calloc(1, sizeof(struct orange_blob));
	if (args_blob == NULL) {
		ERROR("orange_call: Failed to allocate new blob for call arguments!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	if (orange_blob_init(args_blob, NULL, 0) != 0) {
		ERROR("orange_call: Failed to initialize new blob for call arguments!\n");

		free(args_blob);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	const struct orange_blob_field * lua_args = orange_blob_put_attr(args_blob, args);

	if (orange_lua_worker_create_task(&self->lua_worker, session, object, method, args_blob, lua_args, jsonrpc_response) != 0) {
		ERROR("orange_call: Failed to create new deferred lua task!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	return 1;
}

int orange_list(struct orange * self, const char * sid, const char * path, struct orange_blob * response_buffer) {
	if (response_buffer == NULL) {
		ERROR("orange_list: Response buffer is null!\n");
		return -1;
	}

	if (self == NULL || sid == NULL || path == NULL) {
		ERROR("orange_list: Param is null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	pthread_mutex_lock(&self->lock);

	// TODO: Filter returned signatures

	orange_blob_put_string(response_buffer, "result");
	orange_blob_put_attr(response_buffer, orange_blob_field_first_child(orange_blob_head(&self->lua_worker->plugin_signatures)));

	pthread_mutex_unlock(&self->lock);

	return 0;
}

