/** :ms-top-comment
*
* REWRITTEN BY: Riley J. Theriault (she/her) in 2026
* EMAIL: rileyjtheriault@gmail.com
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

#include "orange.h"

#include <glob.h>
#include <math.h>
#include <errno.h>
#include <stdio.h>
#include <pthread.h>
#include <sys/stat.h>

#include <uci.h>

#include "config.h"

#include "json_rpc.h"
#include "orange_user.h"

#include "utils/string.h"
#include "utils/random.h"
#include "utils/internal.h"
#include "utils/crypto/md5.h"
#include "utils/crypto/totp.h"
#include "utils/crypto/crypto.h"
#include "utils/crypto/hmac_sha256.h"

#include "orange_rpc_worker.h"

#define JUCI_ACL_DIR_PATH "/usr/lib/orange/acl/"
#define ORANGE_SESSION_DEFAULT_TIMEOUT (60 * 5)

static int _orange_user_load_config(struct orange_user * self, const struct uci_section * section, const char * acl_directory) {
	struct uci_element * element = NULL;

	bool totp_enabled = false;
	uint32_t totp_time_step = 0;
	const char * totp_secret = NULL;

	uci_foreach_element(&section->options, element) {
		const struct uci_option * option = uci_to_option(element);

		if (option->type == UCI_TYPE_LIST && strcmp(option->e.name, "acls") == 0) {
			const struct uci_element * list_item = NULL;
			uci_foreach_element(&option->v.list, list_item) {
				INFO("Loading acl '%s' for user %s\n", list_item->name, self->username.ptr);
				orange_user_add_acl(self, list_item->name, strlen(acl_directory) > 0 ? acl_directory : JUCI_ACL_DIR_PATH);
			}
		}

		if (option->type == UCI_TYPE_STRING) {
			if (strcmp(option->e.name, "totp_enabled") == 0 && strcmp(option->v.string, "1") == 0) {
				totp_enabled = true;
			} else if (strcmp(option->e.name, "totp_time_step") == 0) {
				errno = 0;
				const long int val = strtol(option->v.string, NULL, 10);

				if (val == 0 || (errno == ERANGE)) {
					ERROR("Failed to load TOTP time step for user %s from UCI config!\n", self->username.ptr);
					return -1;
				}

				totp_time_step = val;
			} else if (strcmp(option->e.name, "totp_secret") == 0) {
				totp_secret = option->v.string;
			}
		}
	}

	if (totp_enabled) {
		if (totp_secret == NULL) {
			ERROR("TOTP secret missing from UCI config!\n");
			return -1;
		}
		if (totp_time_step == 0) {
			ERROR("TOTP time step missing from UCI config!\n");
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

static int _orange_load_users(struct orange * self) {
	if (self == NULL) {
		ERROR("Param is null!\n");
		return -1;
	}

	static const char * config_name = "orange";
	static const char * config_path = "/etc/config/orange";
	struct uci_package * package = NULL;

	struct stat st = { 0 };
	if (stat(config_path, &st) != 0) {
		ERROR("Failed to get permissions for config file: %s!\n", config_path);
		return -1;
	}

	if ((st.st_mode & 0777) != 0600) {
		ERROR("Config file %s must have 0600 permissions! Not loading!\n", config_path);
		return -1;
	}

	const struct uci_ptr ptr = { .package = config_name };
	struct uci_context * context = uci_alloc_context();
	if (context == NULL) {
		ERROR("Failed to allocate new UCI context!\n");
		return -1;
	}

	if (uci_load(context, ptr.package, &package) != UCI_OK || package == NULL) {
		ERROR("Could not find config file /etc/config/%s. Not loading any users!\n", config_name);
		goto fail_uci;
	}

	LOG("Loading users from config /etc/config/%s\n", config_name);

	struct uci_element * section_element;
	struct orange_string username_string;
	size_t lockout_idx;
	size_t user_idx;
	struct orange_user * user;
	uci_foreach_element(&package->sections, section_element) {
		const struct uci_section * section = uci_to_section(section_element);
		if (strcmp(section->type, "login") != 0) {
			continue;
		}

		const char * username = section->e.name;
		if (orange_string_init(&username_string, username) != 0) {
			ERROR("Failed to initialize username string!\n");
			goto fail_uci;
		}

		lockout_idx = 0;
		if (orange_hashmap_emplace(&self->authentication_state.lockouts, &username_string, NULL, &lockout_idx) != 0) {
			ERROR("Failed to add lockout to hashmap!\n");
			goto fail_username;
		}
		struct orange_lockout * lockout = orange_hashmap_get_index_value(&self->authentication_state.lockouts, lockout_idx, struct orange_lockout);
		lockout->failed_attempts = 0;
		lockout->lockout_count = 0;
		lockout->lockout_until = 0;

		user_idx = 0;
		if (orange_hashmap_emplace(&self->users, &username_string, NULL, &user_idx) != 0) {
			ERROR("Failed to add user to map!\n");
			goto fail_lockouts;
		}
		user = orange_hashmap_get_index_value(&self->users, user_idx, struct orange_user);
		if (orange_user_init(user, &username_string) != 0) {
			ERROR("Failed to create new orange_user for account %s\n", username);
			goto fail_user_map;
		}

		if (_orange_user_load_config(user, section, self->acl_path) != 0) {
			ERROR("Failed to load config for user: %s!\n", username);
			goto fail_user;
		}

		LOG("Loaded user %s from UCI config.\n", username);
	}

	uci_free_context(context);
	return 0;
fail_user:
	orange_user_free(user);
	orange_hashmap_remove_index(&self->users, user_idx);
	orange_hashmap_remove_index(&self->authentication_state.lockouts, lockout_idx);
	goto fail_uci;
fail_user_map:
	orange_hashmap_remove_index(&self->users, user_idx);
fail_lockouts:
	orange_hashmap_remove_index(&self->authentication_state.lockouts, lockout_idx);
fail_username:
	free(username_string.ptr);
fail_uci:
	uci_free_context(context);
	return -1;
}

static void _prune_sessions(struct orange * self) {
	orange_hashmap_for_each_not_empty(&self->sessions) {
		struct orange_session * session = orange_hashmap_get_index_value(&self->sessions, i, struct orange_session);

		if (orange_session_expired(session)) {
			pthread_mutex_lock(&session->user->active_session_lock);
			orange_session_free(session);
			orange_hashmap_remove_index(&self->sessions, i);
			pthread_mutex_unlock(&session->user->active_session_lock);
		}
	}
}

static int _get_password_hash(const char * username, const char * shadow_file_path, char ** out_hash, enum orange_shadow_hash_type /* nullable */ * out_type) {
	if (username == NULL || shadow_file_path == NULL || out_hash == NULL) {
		ERROR("Param is null!\n");
		return -1;
	}

	struct stat st = { 0 };
	if (stat(shadow_file_path, &st) != 0) {
		ERROR("Failed to get permissions for shadow file: %s!\n", shadow_file_path);
		return -1;
	}

	if ((st.st_mode & 0777) != 0600) {
		ERROR("Shadow file %s must have 0600 permissions! Not loading!\n", shadow_file_path);
		return 0;
	}

	FILE * shadow_file = fopen(shadow_file_path, "r");
	if (shadow_file == NULL) {
		ERROR("Failed to load shadow file from %s\n", shadow_file_path);
		return -1;
	}

	char line[2048];
	char * hash = NULL;

	sha256_explicit_bzero(line, sizeof(line));

	while (fgets(line, sizeof(line), shadow_file) != NULL) {
		line[strcspn(line, "\r\n")] = '\0';

		char * line_copy = strdup(line);
		if (line_copy == NULL) {
			ERROR("Failed to strdup line!\n");
			break;
		}

		char * save_ptr = NULL;
		const char * current_user = strtok_r(line_copy, ":", &save_ptr);

		if (current_user != NULL && strcmp(current_user, username) == 0) {
			const char * hash_token = strtok_r(NULL, ":", &save_ptr);
			if (hash_token != NULL && hash == NULL) {
				hash = strdup(hash_token);
			}
		}

		sha256_explicit_bzero(line_copy, strlen(line_copy));
		free(line_copy);
	}

	fclose(shadow_file);
	sha256_explicit_bzero(line, sizeof(line));

	if (hash == NULL) {
		ERROR("Failed to fetch password hash for user %s from %s!\n", username, shadow_file_path);
		return -1;
	}

	int ret = -1;
	const size_t hash_len = strlen(hash);
	if (hash_len < 3) {
		sha256_explicit_bzero(hash, strlen(hash));
		free(hash);
		hash = line;
		ret = 1;
	}

	if (crypto_memcmp(hash, "$1$", 3) == 0) {
		if (out_type != NULL) {
			*out_type = ORANGE_SHADOW_HASH_TYPE_MD5CRYPT;
		}
		ret = 0;
	}

	if (crypto_memcmp(hash, "$5$", 3) == 0) {
		if (out_type != NULL) {
			*out_type = ORANGE_SHADOW_HASH_TYPE_SHA256CRYPT;
		}
		ret = 0;
	}

	if (crypto_memcmp(hash, "$6$", 3) == 0) {
		if (out_type != NULL) {
			*out_type = ORANGE_SHADOW_HASH_TYPE_SHA512CRYPT;
		}
		ret = 0;
	}

	if (ret == 0) {
		*out_hash = hash;
	}

	if (ret < 0) {
		sha256_explicit_bzero(hash, strlen(hash));
		free(hash);
	}

	return ret;
}

static int _get_hash_salt(const char * hash, char * salt_buffer, const size_t salt_buffer_size) {
	if (hash == NULL || salt_buffer == NULL) {
		ERROR("Param is null!\n");
		return -1;
	}

	if (strncmp(hash, "$1$", 3) != 0 && strncmp(hash, "$5$", 3) != 0 && strncmp(hash, "$6$", 3) != 0) {
		ERROR("Password hash not in Unix md5crypt, sha256crypt or sha512crypt format (missing $1$, $5$ or $6$)!\n");
		return -1;
	}

	const char * last_dollar = strrchr(hash, '$');
	if (last_dollar == NULL) {
		ERROR("Last dollar sign not found in hash!\n");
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
		ERROR("Second last dollar sign not found in hash!\n");
		return -1;
	}

	const char * salt_start = second_last_dollar + 1;
	const size_t salt_length = (size_t)(last_dollar - salt_start);

	if (salt_length >= salt_buffer_size) {
		ERROR("Salt length of %zu characters larger than output buffer size of %zu characters!\n", salt_length, salt_buffer_size);
		return -1;
	}

	memcpy(salt_buffer, salt_start, salt_length);
	salt_buffer[salt_length] = '\0';

	return 0;
}

static int _orange_get_salt(const struct orange * self, const char * username, char * salt, const uint32_t salt_buf_size, enum orange_shadow_hash_type * hash_type) {
	if (self == NULL || username == NULL || salt == NULL || salt_buf_size == 0) {
		ERROR("Param is null!\n");
		return -1;
	}

	char * hash = NULL;
	if (_get_password_hash(username, ORANGE_SHADOW_FILE, &hash, hash_type) != 0) {
		ERROR("Failed to get password hash for user: %s\n", username);
		return -1;
	}
	const int result = _get_hash_salt(hash, salt, salt_buf_size);

	sha256_explicit_bzero(hash, strlen(hash));
	free(hash);

	return result;
}

static uint64_t _orange_connection_hash(const char * username, const uint64_t peer_id) {
	return noncryptographic_hash(username, strlen(username)) ^ peer_id;
}

static int _orange_create_challenge(struct orange * self, const char * username, const uint64_t peer_id, struct orange_challenge ** new_challenge) {
	struct orange_hashmap * challenges = &self->authentication_state.challenges;

	if (challenges->size >= ORANGE_MAX_PENDING_CHALLENGES) {
		LOG("Pending login challenge map size reached limit! Clearing all pending login challenges...\n");
		if (orange_hashmap_erase(challenges) != 0) {
			ERROR("Failed to erase pending challenge map!\n");
			return -1;
		}
	}

	const uint64_t challenge_id = _orange_connection_hash(username, peer_id);

	size_t challenge_idx = 0;
	if (orange_hashmap_emplace(challenges, &challenge_id, NULL, &challenge_idx) < 0) {
		ERROR("Failed to emplace challenge in map!\n");
		pthread_mutex_unlock(&self->lock);
		return -1;
	}
	struct orange_challenge * challenge = orange_hashmap_get_index_value(challenges, challenge_idx, struct orange_challenge);
	if (generate_random_hex(challenge->server_challenge, 32, sizeof(challenge->server_challenge)) != 0) {
		ERROR("Failed to generate server challenge!\n");

		orange_hashmap_remove_index(challenges, challenge_idx);

		pthread_mutex_unlock(&self->lock);

		return -1;
	}
	challenge->timestamp = (uint64_t)(time(NULL));

	*new_challenge = challenge;

	return 0;
}

static int _orange_get_challenge(struct orange * self, const uint64_t challenge_id, struct orange_challenge ** challenge_out, size_t * idx_out) {
	struct orange_hashmap * challenges = &self->authentication_state.challenges;

	size_t challenge_idx = 0;
	if (orange_hashmap_find(challenges, &challenge_id, &challenge_idx) != 0) {
		return 1;
	}
	struct orange_challenge * challenge = orange_hashmap_get_index_value(challenges, challenge_idx, struct orange_challenge);

	const uint64_t current_timestamp = (uint64_t)(time(NULL));
	if (challenge->timestamp + ORANGE_CHALLENGE_EXPIRATION_TIME <= current_timestamp) {
		INFO("Login attempted with expired challenge!\n");

		if (orange_hashmap_remove_index(challenges, challenge_idx) != 0) {
			ERROR("Failed to delete expired challenge!\n");
			return -1;
		}

		return 1;
	}

	*challenge_out = challenge;
	*idx_out = challenge_idx;

	return 0;
}

static int _try_auth_hmac_sha256(const char * username, const char * client_response, const char * client_challenge,
	const char * server_challenge, bool * auth_success, char * server_response, const size_t server_response_buf_size) {

	if (username == NULL || client_response == NULL || client_challenge == NULL || server_challenge == NULL
		|| auth_success == NULL || server_response == NULL) {

		ERROR("Param is null!\n");
		return -1;
	}

	if (server_response_buf_size < SHA256_HASH_SIZE * 2 + 1) {
		ERROR("Server response buffer too small!\n");
		return -1;
	}

	char * hash = NULL;
	if (_get_password_hash(username, ORANGE_SHADOW_FILE, &hash, NULL) != 0) {
		ERROR("Failed to fetch password hash for user %s from %s!\n", username, ORANGE_SHADOW_FILE);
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

	*auth_success = crypto_memcmp(expected_response, client_response, SHA256_HASH_SIZE * 2) == 0;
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
		ERROR("Param is null!\n");
		return -1;
	}

	char * hash = NULL;
	if (_get_password_hash(username, ORANGE_SHADOW_FILE, &hash, NULL) != 0) {
		ERROR("Failed to fetch password hash for user %s from %s!\n", username, ORANGE_SHADOW_FILE);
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

	*auth_success = crypto_memcmp(expected_response, client_response, MD5_HASH_SIZE * 2) == 0;
	md5_explicit_bzero(expected_response, sizeof(expected_response));

	return 0;
}
#endif

static int _try_auth_totp(const struct orange_user * user, const char * totp_response, const char * server_challenge, bool * auth_success) {
	if (user == NULL || server_challenge == NULL || auth_success == NULL) {
		ERROR("Param is null!\n");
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
		if (totp_base32_to_bytes(user->totp_secret.ptr, secret_bytes, &secret_size) != 0) {
			ERROR("Failed to convert TOTP secret to raw bytes!\n");
			sha256_explicit_bzero(secret_bytes, sizeof(secret_bytes));
			return -1;
		}

		if (totp_generate_hmac_sha1(secret_bytes, secret_size, user->totp_time_step, 6, expected_totp, sizeof(expected_totp)) != 0) {
			ERROR("Failed to generate expected TOTP!\n");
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

		*auth_success = crypto_memcmp(expected_response, totp_response, SHA256_HASH_SIZE * 2) == 0;
		sha256_explicit_bzero(expected_response, sizeof(expected_response));

		return 0;
	}

	totp_base32_to_bytes("AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA", secret_bytes, &secret_size);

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

	expected_response[0] = crypto_memcmp(expected_response, garbage, SHA256_HASH_SIZE * 2) == 0;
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

	char * hash = NULL;
	if (_get_password_hash("nobody", ORANGE_SHADOW_FILE, &hash, NULL) == 0) {
		sha256_explicit_bzero(hash, strlen(hash));
		free(hash);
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

		expected_response[0] = crypto_memcmp(expected_response, garbage, MD5_HASH_SIZE * 2) == 0;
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

		expected_response[0] = crypto_memcmp(expected_response, garbage, SHA256_HASH_SIZE * 2) == 0;
		sha256_explicit_bzero(expected_response, SHA256_HASH_SIZE * 2 + 1);

		hmac_sha256_init(&context, garbage, hash_length);
		hmac_sha256_update(&context, client_challenge, strlen(client_challenge));
		hmac_sha256_digest(&context, digest);

		for (uint32_t i = 0; i < SHA256_HASH_SIZE; ++i) {
			snprintf(expected_response + (i << 1), 3, "%02x", digest[i]);
		}
		sha256_explicit_bzero(expected_response, SHA256_HASH_SIZE * 2 + 1);
#if ORANGE_ALLOW_MD5_AUTHENTICATION
	}
#endif

	uint8_t secret_bytes[128] = { 0 };
	size_t secret_size = sizeof(secret_bytes);
	totp_base32_to_bytes("AAAAAAAAAAAAAAAAAAAAAAAAAAAAAAAA", secret_bytes, &secret_size);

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

	expected_response[0] = crypto_memcmp(expected_response, totp_response, SHA256_HASH_SIZE * 2) == 0;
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
		ERROR("Param is null!\n");
		return NULL;
	}

	INFO("Creating new orangerpc state...\n");

	struct orange * self = calloc(1, sizeof(struct orange));
	if (self == NULL) {
		ERROR("Failed to allocate new orangerpc state!\n");
		return NULL;
	}

	if (pthread_mutex_init(&self->lock, NULL) != 0) {
		goto fail_self;
	}

	self->plugin_path = strdup(plugin_path);
	if (self->plugin_path == NULL) {
		ERROR("Failed to strdup plugin path!\n");
		goto fail_self;
	}

	self->acl_path = strdup(acl_path);
	if (self->acl_path == NULL) {
		ERROR("Failed to strdup acl path!\n");
		goto fail_plugin_path;
	}

	if (orange_hashmap_init(&self->users, sizeof(struct orange_string), sizeof(struct orange_user), _cmp_string, _hash_string) != 0) {
		ERROR("Failed to create new user map!\n");
		goto fail_acl_path;
	}

	if (orange_hashmap_init(&self->sessions, sizeof(struct orange_string), sizeof(struct orange_session), _cmp_string, _hash_string) != 0) {
		ERROR("Failed to create new session map!\n");
		goto fail_users_map;
	}

	if (generate_random_bytes(self->authentication_state.server_seed, sizeof(self->authentication_state.server_seed)) != 0) {
		ERROR("Failed to generate server seed!\n");
		goto fail_session_map;
	}

	if (orange_hashmap_init(&self->authentication_state.challenges, sizeof(uint64_t),
		sizeof(struct orange_challenge), _orange_cmp_challenge_id, _orange_hash_challenge_id) != 0) {
		ERROR("Failed to create new hashmap for login challenges!\n");
		goto fail_session_map;
	}

	if (orange_hashmap_init(&self->authentication_state.lockouts, sizeof(struct orange_string),
		sizeof(struct orange_lockout), _cmp_string, _hash_string) != 0) {
		ERROR("Failed to create new lockout hashmap!\n");
		goto fail_challenge_map;
	}

	INFO("Loading users...\n");

	if (_orange_load_users(self) != 0) {
		ERROR("Failed to load users!\n");
		goto fail_lockout_map;
	}

	self->rpc_worker = NULL;

	return self;

fail_lockout_map:
	orange_hashmap_free(&self->authentication_state.lockouts);
fail_challenge_map:
	orange_hashmap_free(&self->authentication_state.challenges);
fail_session_map:
	orange_hashmap_free(&self->sessions);
fail_users_map:
	orange_hashmap_free(&self->users);
fail_acl_path:
	free(self->acl_path);
fail_plugin_path:
	free(self->plugin_path);
fail_self:
	free(self);
	return NULL;
}

int orange_init_rpc_worker(struct orange * self, const orange_server_t websocker_server) {
	if (orange_rpc_worker_new(&self->rpc_worker, websocker_server, self, self->plugin_path) != 0) {
		ERROR("Failed to initialize rpc workers!\n");
		return -1;
	}

	INFO("Initialized rpc task worker threads\n");

	return 0;
}

void orange_delete(struct orange ** _self) {
	struct orange * self = *_self;

	pthread_mutex_lock(&self->lock);

	INFO("Cleaning up %zu active sessions...\n", self->sessions.size);
	orange_hashmap_for_each_not_empty(&self->sessions) {
		struct orange_session * session = orange_hashmap_get_index_value(&self->sessions, i, struct orange_session);
		struct orange_user * user = session->user;
		pthread_mutex_lock(&user->active_session_lock);
		orange_session_free(session);
		pthread_mutex_unlock(&user->active_session_lock);
	}
	orange_hashmap_free(&self->sessions);

	INFO("Cleaning up %zu users...\n", self->users.size);
	orange_hashmap_for_each_not_empty(&self->users) {
		struct orange_user * user = orange_hashmap_get_index_value(&self->users, i, struct orange_user);
		orange_user_free(user);
	}

	orange_hashmap_free(&self->users);
	INFO("Cleaning up rpc call workers..\n");
	orange_rpc_worker_delete(&self->rpc_worker);

	INFO("Cleaning up %zu pending challenges...\n", self->authentication_state.challenges.size);
	orange_hashmap_free(&self->authentication_state.challenges);

	INFO("Cleaning up lockouts for %zu users...\n", self->authentication_state.lockouts.size);
	orange_hashmap_free(&self->authentication_state.lockouts);

	free(self->plugin_path);
	self->plugin_path = NULL;
	free(self->acl_path);
	self->acl_path = NULL;

	pthread_mutex_unlock(&self->lock);
	pthread_mutex_destroy(&self->lock);
	free(self);
	_self = NULL;

	INFO("Successfully cleaned up orangerpcd state.\n");
}

int orange_challenge(struct orange * self, const char * username, const uint64_t peer_id, struct orange_blob * blob) {
	char salt[32] = { 0 };
	enum orange_shadow_hash_type hash_type = 0;

	const size_t username_len = strlen(username);

	pthread_mutex_lock(&self->lock);

	struct hmac_sha256_context hmac_context;
	hmac_sha256_init(&hmac_context, self->authentication_state.server_seed, sizeof(self->authentication_state.server_seed));
	hmac_sha256_update(&hmac_context, username, username_len);

	uint8_t digest[SHA256_HASH_SIZE];
	hmac_sha256_digest(&hmac_context, digest);

	const struct orange_string username_string = { .ptr = (char *)(username), .len = username_len };

	size_t user_idx = 0;
	if (orange_hashmap_find(&self->users, &username_string, &user_idx) != 0) {
		const char * hash_type_str;
		size_t salt_len;
		switch (digest[0] % 3) {
			case 0: {
				hash_type_str = "md5crypt";
				salt_len = 8;
				break;
			}
			case 1: {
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
		salt[salt_len] = '\0';

		char challenge[65] = { 0 };
		if (generate_random_hex(challenge, 32, sizeof(challenge)) != 0) {
			pthread_mutex_unlock(&self->lock);
			orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INTERNAL_ERROR);
			return -1;
		}

		orange_blob_put_string(blob, "result");
		const orange_blob_offset_t challenge_result_table = orange_blob_open_table(blob);
		orange_blob_put_string(blob, "token");
		orange_blob_put_string(blob, challenge);
		orange_blob_put_string(blob, "salt");
		orange_blob_put_string(blob, salt);
		orange_blob_put_string(blob, "hash_type");
		orange_blob_put_string(blob, hash_type_str);
		orange_blob_close_table(blob, challenge_result_table);

		pthread_mutex_unlock(&self->lock);
		return 0;
	}

	if (_orange_get_salt(self, username, salt, sizeof(salt), &hash_type) != 0) {
		pthread_mutex_unlock(&self->lock);
		ERROR("No salt in shadow file for account '%s'!", username);
		orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INTERNAL_ERROR);
		return -1;
	}

	struct orange_challenge * challenge = NULL;
	if (_orange_create_challenge(self, username, peer_id, &challenge) != 0) {
		pthread_mutex_unlock(&self->lock);
		ERROR("Failed to create challenge for user %s!\n", username);
		orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INTERNAL_ERROR);
		return -1;
	}

	orange_blob_put_string(blob, "result");
	const orange_blob_offset_t challenge_result_table = orange_blob_open_table(blob);
	orange_blob_put_string(blob, "token");
	orange_blob_put_string(blob, challenge->server_challenge);
	orange_blob_put_string(blob, "salt");
	orange_blob_put_string(blob, salt);
	sha256_explicit_bzero(salt, sizeof(salt));
	orange_blob_put_string(blob, "hash_type");

	if (hash_type == ORANGE_SHADOW_HASH_TYPE_MD5CRYPT) {
		orange_blob_put_string(blob, "md5crypt");
	} else if (hash_type == ORANGE_SHADOW_HASH_TYPE_SHA256CRYPT) {
		orange_blob_put_string(blob, "sha256crypt");
	} else if (hash_type == ORANGE_SHADOW_HASH_TYPE_SHA512CRYPT) {
		orange_blob_put_string(blob, "sha512crypt");
	} else {
		orange_blob_put_string(blob, "unknown");
	}

	orange_blob_close_table(blob, challenge_result_table);

	pthread_mutex_unlock(&self->lock);

	return 0;
}

int orange_login(struct orange * self, const char * username, const char * client_response, const char * client_challenge,
				 const char * totp_response, const uint64_t peer_id, struct orange_blob * response_buffer) {
	const struct orange_string username_string = { .ptr = (char *)(username), .len = strlen(username) };

	pthread_mutex_lock(&self->lock);

	struct hmac_sha256_context hmac_context;
	hmac_sha256_init(&hmac_context, self->authentication_state.server_seed, sizeof(self->authentication_state.server_seed));
	hmac_sha256_update(&hmac_context, username, username_string.len);

	uint8_t username_digest[SHA256_HASH_SIZE];
	hmac_sha256_digest(&hmac_context, username_digest);

	size_t user_idx = 0;
	if (orange_hashmap_find(&self->users, &username_string, &user_idx) != 0) {
		_fake_try_auth(self, username_digest, client_response, client_challenge, totp_response);
		pthread_mutex_unlock(&self->lock);
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_ACCESS_DENIED);
		return 0;
	}
	struct orange_user * user = orange_hashmap_get_index_value(&self->users, user_idx, struct orange_user);

	size_t lockout_idx = 0;
	if (orange_hashmap_find(&self->authentication_state.lockouts, &username_string, &lockout_idx) != 0) {
		_fake_try_auth(self, username_digest, client_response, client_challenge, totp_response);
		pthread_mutex_unlock(&self->lock);
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_ACCESS_DENIED);
		return 0;
	}
	struct orange_lockout * lockout = orange_hashmap_get_index_value(&self->authentication_state.lockouts, lockout_idx, struct orange_lockout);

	const uint64_t current_timestamp = (uint64_t)(time(NULL));
	if (lockout->lockout_until > current_timestamp) {
		const uint64_t lockout_seconds = lockout->lockout_until - current_timestamp;
		_fake_try_auth(self, username_digest, client_response, client_challenge, totp_response);
		pthread_mutex_unlock(&self->lock);
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_ACCESS_DENIED);
		return 0;
	}

	TRACE("Trying authentication for user: %s\n", username);

	const uint64_t challenge_id = _orange_connection_hash(username, peer_id);

	struct orange_challenge * challenge = NULL;

	size_t challenge_idx = 0;
	if (_orange_get_challenge(self, challenge_id, &challenge, &challenge_idx) != 0) {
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
			ERROR("Failed to try MD5 authentication for user %s!\n", username);
			pthread_mutex_unlock(&self->lock);
			orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);
			return -1;
		}
	} else {
#endif
		if (_try_auth_hmac_sha256(username, client_response, client_challenge, challenge->server_challenge, &auth_success,
			server_response, sizeof(server_response)) != 0) {
			ERROR("Failed to try HMAC-SHA-256 authentication for user %s!\n", username);
			pthread_mutex_unlock(&self->lock);
			orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);
			return -1;
		}
#if ORANGE_ALLOW_MD5_AUTHENTICATION
	}
#endif

	bool totp_success = false;
	if (_try_auth_totp(user, totp_response, challenge->server_challenge, &totp_success) != 0) {
		ERROR("Failed to try TOTP authentication for user %s!\n", username);
		pthread_mutex_unlock(&self->lock);
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);
		return -1;
	}

	if (orange_hashmap_remove_index(&self->authentication_state.challenges, challenge_idx)) {
		ERROR("Failed to delete pending challenge for user %s!\n", username);
		sha256_explicit_bzero(server_response, sizeof(server_response));
		pthread_mutex_unlock(&self->lock);
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);
		return -1;
	}

	if (auth_success && totp_success) {
		LOG("Login success for user %s\n", username);
		lockout->failed_attempts = 0;
		lockout->lockout_count = 0;

		_prune_sessions(self);
		const struct orange_string sid = { .ptr = calloc(1, 65), .len = 64 };
		if (sid.ptr == NULL || generate_random_hex(sid.ptr, 32, 65) != 0) {
			ERROR("Failed to create new session ID for user %s\n", username);
			free(sid.ptr);
			sha256_explicit_bzero(server_response, sizeof(server_response));
			pthread_mutex_unlock(&self->lock);
			orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);
			return -1;
		}

		size_t session_idx = 0;
		if (orange_hashmap_emplace(&self->sessions, &sid, NULL, &session_idx) != 0) {
			ERROR("Failed to add new new session to map!\n", username);
			sha256_explicit_bzero(server_response, sizeof(server_response));
			pthread_mutex_unlock(&self->lock);
			orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);
			return -1;
		}
		struct orange_session * session = orange_hashmap_get_index_value(&self->sessions, session_idx, struct orange_session);

		if (orange_session_init(user, ORANGE_SESSION_DEFAULT_TIMEOUT, session, &sid) != 0) {
			ERROR("Failed to create new session for user %s\n", username);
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

			sha256_explicit_bzero(server_response, sizeof(server_response));
#if ORANGE_ALLOW_MD5_AUTHENTICATION
		}
#endif

		orange_blob_close_table(response_buffer, result_table);
		pthread_mutex_unlock(&self->lock);
		return 0;
	}

	LOG("Login failed for %s! Attempt %u/5 before lockout.\n", username, lockout->failed_attempts + 1);
	if ((lockout->failed_attempts += 1) >= ORANGE_LOCKOUT_MAX_ATTEMPTS) {
		lockout->failed_attempts = 0;
		lockout->lockout_count += 1;
		if (lockout->lockout_count < 100) {
			const uint64_t lockout_time = ORANGE_LOCKOUT_BASE_TIME * pow(lockout->lockout_count, 2);
			lockout->lockout_until = current_timestamp + lockout_time;
			LOG("User %s locked out for %llu seconds due to repeated failed login attempts.\n", username, lockout_time);
		} else {
			lockout->lockout_until = (uint64_t)(-1);
			LOG("User %s permanently locked out due to repeated failed login attempts.\n", username);
		}
	}

	pthread_mutex_unlock(&self->lock);

	orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_ACCESS_DENIED);

	return 0;
}

int orange_logout(struct orange * self, const char * sid, struct orange_blob * blob) {
	const struct orange_string sid_string = { .ptr = (char *)(sid), .len = strlen(sid) };

	pthread_mutex_lock(&self->lock);

	size_t session_idx = 0;
	if (orange_hashmap_find(&self->sessions, &sid_string, &session_idx) != 0) {
		ERROR("Can't find session!\n");
		pthread_mutex_unlock(&self->lock);
		orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
		return -1;
	}

	struct orange_session * session = orange_hashmap_get_index_value(&self->sessions, session_idx, struct orange_session);
	orange_session_free(session);

	if (orange_hashmap_remove_index(&self->sessions, session_idx) != 0) {
		ERROR("Failed to remove session from map!\n");
		pthread_mutex_unlock(&self->lock);
		orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INTERNAL_ERROR);
		return -1;
	}

	pthread_mutex_unlock(&self->lock);

	orange_blob_put_string(blob, "result");
	const orange_blob_offset_t result_table = orange_blob_open_table(blob);
	orange_blob_put_string(blob, "success");
	orange_blob_put_bool(blob, true);
	orange_blob_close_table(blob, result_table);
	return 0; 
}

int orange_call(struct orange * self, const char * sid, const char * object, const char * method, const struct orange_blob_field * args, struct orange_jsonrpc_response * jsonrpc_response) {
	struct orange_blob * blob = &jsonrpc_response->message->buf;

	const struct orange_string sid_string = { .ptr = (char *)(sid), .len = strlen(sid) };

	pthread_mutex_lock(&self->lock);

	size_t session_idx = 0;
	if (orange_hashmap_find(&self->sessions, &sid_string, &session_idx) != 0) {
		DEBUG("Could not find session for request!\n");
		pthread_mutex_unlock(&self->lock);
		orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_NOT_LOGGED_IN);
		return 0;
	}
	struct orange_session * session = orange_hashmap_get_index_value(&self->sessions, session_idx, struct orange_session);

	if (orange_session_expired(session)) {
		DEBUG("Session expired!\n");
		orange_session_free(session);
		if (orange_hashmap_remove_index(&self->sessions, session_idx) != 0) {
			ERROR("Failed to remove expired session from map!\n");
			pthread_mutex_unlock(&self->lock);
			orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INTERNAL_ERROR);
			return -1;
		}
		orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_SESSION_EXPIRED);
		pthread_mutex_unlock(&self->lock);
		return 0;
	}

	bool session_has_rpc_execute = false;
	if (orange_session_access(session, "rpc", object, method, "x", &session_has_rpc_execute) != 0) {
		ERROR("Failed to check if session has RPC execute permissions for method %s in object %s!\n", method, object);
		pthread_mutex_unlock(&self->lock);
		orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INTERNAL_ERROR);
		return -1;
	}

	if (!session_has_rpc_execute) {
		pthread_mutex_unlock(&self->lock);
		orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_PERMISSION_DENIED);
		ERROR("User %s does not have permission to execute rpc call to method %s from object %s!\n", session->user->username.ptr, method, object);
		return 0;
	}

	pthread_mutex_lock(&session->user->active_session_lock);
	pthread_mutex_unlock(&self->lock);

	struct orange_blob args_blob = { 0 };
	if (orange_blob_init(&args_blob, 0) != 0) {
		ERROR("Failed to initialize new blob for call arguments!\n");
		orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INTERNAL_ERROR);
		return -1;
	}

	const struct orange_blob_field * lua_args = orange_blob_put_field(&args_blob, args);

	if (orange_rpc_worker_create_task(self->rpc_worker, session, object, method, &args_blob, lua_args, jsonrpc_response) != 0) {
		ERROR("Failed to create new rpc task!\n");
		orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INTERNAL_ERROR);
		return -1;
	}

	return 1;
}

static bool _match_pattern(const char * str, const char * pat) {
	const char * s = str;
	const char * p = pat;
	const char * star_s = NULL;
	const char * star_p = NULL;
	while (*s != '\0') {
		if (*p == *s) {
			s++;
			p++;
		} else if (*p == '*') {
			star_p = p++;
			star_s = s;
		} else if (star_p != NULL) {
			p = star_p + 1;
			s = ++star_s;
		} else {
			return false;
		}
	}
	for (; *p == '*'; ++p) {

	}
	return *p == '\0';
}

int orange_list(struct orange * self, const char * sid, const char * path, struct orange_blob * blob) {
	pthread_mutex_lock(&self->lock);

	const struct orange_string sid_str = { .ptr = (char *)(sid), .len = strlen(sid) };

	size_t session_idx = 0;
	if (orange_hashmap_find(&self->sessions, &sid_str, &session_idx) != 0) {
		orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_ACCESS_DENIED);
		return -1;
	}

	struct orange_session * session = orange_hashmap_get_index_value(&self->sessions, session_idx, struct orange_session);

	const bool filter = path != NULL && strcmp(path, "*") != 0;

	orange_blob_put_string(blob, "result");
	const orange_blob_offset_t res_table = orange_blob_open_table(blob);

	const struct orange_blob_field * signatures = orange_blob_field_first_child(orange_blob_head(&self->rpc_worker->plugin_signatures));

	const struct orange_blob_field * object_name = NULL;
	const struct orange_blob_field * object = NULL;
	orange_blob_field_for_each_kv(signatures, object_name, object) {
		const char * object_name_str = orange_blob_field_get_string(object_name);

		bool access = false;
		if (orange_session_access(session, "rpc", object_name_str,
			"*", "x", &access) != 0 || !access) {
			continue;
		}

		if (filter && !_match_pattern(object_name_str, path)) {
			continue;
		}

		orange_blob_put_field(blob, object_name);
		const orange_blob_offset_t obj_table = orange_blob_open_table(blob);

		if (orange_blob_field_type(object) == ORANGE_BLOB_FIELD_TABLE) {
			const struct orange_blob_field * method_name = NULL;
			const struct orange_blob_field * method_signature = NULL;
			orange_blob_field_for_each_kv(object, method_name, method_signature) {
				const char * method_name_str = orange_blob_field_get_string(method_name);
				if (orange_session_access(session, "rpc", object_name_str, method_name_str, "x", &access) != 0 || !access) {
					continue;
				}

				orange_blob_put_field(blob, method_name);
				orange_blob_put_field(blob, method_signature);
			}
		}

		orange_blob_close_table(blob, obj_table);
	}

	orange_blob_close_table(blob, res_table);

	pthread_mutex_unlock(&self->lock);

	return 0;
}

