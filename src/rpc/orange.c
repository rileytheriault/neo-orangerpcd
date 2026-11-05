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

#include <stdio.h>
#include <unistd.h>
#include <dirent.h>
#include <glob.h>
#include <math.h>
#include <fcntl.h>
#include <shadow.h>
#include <pthread.h>

#include <uci.h>
#include "../blobpack/blobpack.h"

#include "orange.h"
#include "json_rpc.h"
#include "orange_user.h"
#include "../utils/md5.h"
#include "../utils/string.h"
#include "../lua/orange_lua.h"
#include "../lua/orange_luaobject.h"
#include "../lua/orange_lua_worker.h"

#define JUCI_ACL_DIR_PATH "/usr/lib/orange/acl/"
#define ORANGE_SESSION_DEFAULT_TIMEOUT (60 * 5)

int orange_debug_level = 0;

static void _orange_user_load_acls(struct orange_user * self, const struct uci_section * section){
	struct uci_element * element = NULL;

	uci_foreach_element(&section->options, element) {
		const struct uci_option * option = uci_to_option(element);

		if (option->type != UCI_TYPE_LIST) {
			continue;
		}

		if (strcmp(option->e.name, "acls") != 0) {
			continue;
		}

		struct uci_element * list_item = NULL;
		uci_foreach_element(&option->v.list, list_item) {
			orange_user_add_acl(self, list_item->name);
		}
	}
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
	if (self == NULL) {
		ERROR("_orange_free_lockouts: Self is null!\n");
		return -1;
	}

	if (self->authentication_state == NULL) {
		ERROR("_orange_free_lockouts: Authentication state is null!\n");
		return -1;
	}

	if (self->authentication_state->lockouts == NULL) {
		ERROR("_orange_free_lockouts: Lockout list is null!\n");
		return -1;
	}

	const struct orange_hashmap * lockouts = self->authentication_state->lockouts;

	ORANGE_HASHMAP_FOR_EACH_NOT_EMPTY(lockouts) {
		struct orange_lockout * lockout = ORANGE_HASHMAP_GET_INDEX_VALUE(lockouts, i, struct orange_lockout);

		if (lockout == NULL) {
			ERROR("_orange_free_lockouts: Null lockout in map!\n");
			continue;
		}

		if (lockout->username == NULL) {
			ERROR("_orange_free_lockouts: Null lockout username!\n");
			continue;
		}

		if (orange_string_delete(&lockout->username) != 0) {
			ERROR("_orange_free_lockouts: Failed to delete lockout username!\n");
		}
	}

	if (orange_hashmap_delete(&self->authentication_state->lockouts) != 0) {
		ERROR("_orange_free_lockouts: Failed to delete lockout map!\n");
		return -1;
	}

	return 0;
}

static int _orange_load_users(struct orange * self) {
#ifdef HAVE_UCI_H

	if (self == NULL) {
		ERROR("_orange_load_users: Self is null!\n");
		return -1;
	}

	if (self->authentication_state == NULL) {
		ERROR("_orange_allocate_lockouts: Authentication state is null!\n");
		return -1;
	}

	struct orange_hashmap * lockouts = NULL;

	if (orange_hashmap_new(&lockouts, sizeof(struct orange_string), sizeof(struct orange_lockout), _cmp_string, _hash_string) != 0) {
		ERROR("_orange_allocate_lockouts: Failed to create new lockout hashmap!\n");
		return -1;
	}

	self->authentication_state->lockouts = lockouts;

	static const char * config_name = "orange";
	struct uci_package * p = NULL;
	struct uci_section * s;
	struct uci_element * e;
	struct uci_ptr ptr = { .package = config_name };
	struct uci_context * uci = uci_alloc_context();

	uci_load(uci, ptr.package, &p);

	if (p == NULL) {
		ERROR("_orange_load_users: Could not find config file /etc/config/%s. Not loading any users!\n", config_name);
		return -1;
	}

	LOG("_orange_load_users: Loading users from config /etc/config/%s\n", config_name);

	uint32_t user_count = 0;

	uci_foreach_element(&p->sections, e) {
		s = uci_to_section(e);

		if (strcmp(s->type, "login") != 0) {
			continue;
		}

		const char * username = s->e.name;

		if (username == NULL) {
			ERROR("_orange_load_users: Username from UCI config is null!\n");

			uci_free_context(uci);

			return -1;
		}

		struct orange_string * username_string = NULL;
		if (orange_string_new(&username_string, username) != 0) {
			ERROR("_orange_load_users: Failed to create new string for username!\n");

			uci_free_context(uci);

			return -1;
		}

		size_t lockout_idx = 0;
		if (orange_hashmap_emplace(lockouts, username_string, NULL, &lockout_idx) != 0) {
			ERROR("_orange_load_users: Failed to add lockout to hashmap!\n");

			uci_free_context(uci);

			return -1;
		}

		struct orange_lockout * lockout = ORANGE_HASHMAP_GET_INDEX_VALUE(lockouts, lockout_idx, struct orange_lockout);

		lockout->username = username_string;
		lockout->failed_attempts = 0;
		lockout->lockout_count = 0;
		lockout->lockout_until = 0;

		username_string = NULL;
		if (orange_string_new(&username_string, username) != 0) {
			ERROR("_orange_load_users: Failed to create new string for username!\n");

			uci_free_context(uci);

			return -1;
		}

		size_t user_idx = 0;
		if (orange_hashmap_emplace(self->users, username_string, NULL, &user_idx) != 0) {
			ERROR("_orange_load_users: Failed to add user to map!\n");

			uci_free_context(uci);

			return -1;
		}

		struct orange_user * user = ORANGE_HASHMAP_GET_INDEX_VALUE(self->users, user_idx, struct orange_user);

		if (orange_user_new(username_string, user) != 0) {
			ERROR("_orange_load_users: Failed to create new orange_user for account %s\n", username);

			uci_free_context(uci);

			return -1;
		}

		_orange_user_load_acls(user, s);

		LOG("_orange_load_users: Loaded user %s from UCI config.\n", username);
	}

	uci_free_context(uci);
#endif
	return 0;
}

static int _orange_get_lockout(const struct orange_authentication_state * authentication_state, const char * username, struct orange_lockout ** out_lockout) {
	if (authentication_state == NULL) {
		ERROR("_orange_get_lockout: Authentication state is null!\n");
		return -1;
	}

	if (username == NULL || out_lockout == NULL) {
		ERROR("_orange_get_lockout: Param is null!\n");
		return -1;
	}

	const size_t username_length = strlen(username);
	if (username_length == 0) {
		ERROR("_orange_get_lockout: Username length is 0!\n");
		return -1;
	}

	if (authentication_state->lockouts == NULL) {
		ERROR("_orange_get_lockout: Lockout list is null!\n");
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

static char *_load_file(const char *path){
	int fd = open(path, O_RDONLY); 
	if(fd == -1) return NULL; 
	int filesize = lseek(fd, 0, SEEK_END); 
	lseek(fd, 0, SEEK_SET); 
	char *text = calloc(1, filesize + 1); 
	assert(text); 
	int ret = read(fd, text, filesize); 
	close(fd); 
	if(ret != filesize) { free(text); return NULL; }
	return text; 
}

static struct orange_session * _find_session(const struct orange * self, const char * sid) {
	if (sid == NULL || strlen(sid) == 0) {
		return NULL;
	}

	struct orange_string sid_string = { .ptr = (char *)(sid), .len = strlen(sid) };

	size_t session_idx = 0;
	if (orange_hashmap_find(self->sessions, &sid_string, &session_idx) != 0) {
		return NULL;
	}

	return ORANGE_HASHMAP_GET_INDEX_VALUE(self->sessions, session_idx, struct orange_session);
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

static int _get_password_hash(const char * username, const char * shadow_file_path, char ** out_hash) {
	if (username == NULL || shadow_file_path == NULL || out_hash == NULL) {
		ERROR("_get_password_hash: Param is null!\n");
		return -1;
	}

	FILE * shadow_file = fopen(shadow_file_path, "r");
	if (shadow_file == NULL) {
		ERROR("_get_password_hash: Failed to load shadow file from %s\n", shadow_file_path);
		return -1;
	}

	char line[1024];
	char * hash = NULL;

	md5_explicit_bzero(line, sizeof(line));

	while (fgets(line, sizeof(line), shadow_file) != NULL) {
		line[strcspn(line, "\r\n")] = '\0';

		char * line_copy = strdup(line);
		if (line_copy == NULL) {
			ERROR("_get_password_hash: Failed to strdup line!\n");
			break;
		}

		char * save_ptr = NULL;
		char * current_user = strtok_r(line_copy, ":", &save_ptr);

		if (current_user != NULL && strcmp(current_user, username) == 0) {
			char * hash_token = strtok_r(NULL, ":", &save_ptr);
			if (hash_token) {
				hash = strdup(hash_token);
			}

			if (line_copy != NULL) {
				md5_explicit_bzero(line_copy, strlen(line_copy));
				free(line_copy);
				line_copy = NULL;
			}

			break;
		}

		if (line_copy != NULL) {
			md5_explicit_bzero(line_copy, strlen(line_copy));
			free(line_copy);
			line_copy = NULL;
		}
	}

	if (hash == NULL) {
		ERROR("_get_password_hash: Failed to fetch password hash for user %s from %s!\n", username, shadow_file_path);

		fclose(shadow_file);
		md5_explicit_bzero(line, sizeof(line));

		return -1;
	}

	const size_t hash_length = strlen(hash);

	if (hash_length < UNIX_MD5CRYPT_MINIMUM_HASH_LENGTH || hash_length > UNIX_MD5CRYPT_MAXIMUM_HASH_LENGTH) {
		ERROR("_get_password_hash: md5crypt hash length is invalid!\n");

		if (hash != NULL) {
			md5_explicit_bzero(hash, hash_length);
			free(hash);
			hash = NULL;
		}

		fclose(shadow_file);
		md5_explicit_bzero(line, sizeof(line));

		return -1;
	}

	if (strncmp(hash, "$1$", 3) != 0) {
		ERROR("_get_password_hash: Password hash for user %s from %s is not in Unix md5crypt format (missing $1$)!\n", username, shadow_file_path);

		if (hash != NULL) {
			md5_explicit_bzero(hash, hash_length);
			free(hash);
			hash = NULL;
		}

		fclose(shadow_file);
		md5_explicit_bzero(line, sizeof(line));

		return -1;
	}

	fclose(shadow_file);
	md5_explicit_bzero(line, sizeof(line));

	*out_hash = hash;

	return 0;
}

static int _get_md5crypt_salt(const char * hash, char * salt_buffer, const size_t salt_buffer_size) {
	if (hash == NULL || salt_buffer == NULL) {
		ERROR("_get_md5crypt_salt: Param was null!\n");
		return -1;
	}

	const size_t hash_length = strlen(hash);

	if (hash_length < UNIX_MD5CRYPT_MINIMUM_HASH_LENGTH || hash_length > UNIX_MD5CRYPT_MAXIMUM_HASH_LENGTH) {
		ERROR("_get_md5crypt_salt: Unix md5crypt hash length of %zu is invalid!\n", hash_length);
		return -1;
	}

	if (strncmp(hash, "$1$", 3) != 0) {
		ERROR("_get_md5crypt_salt: Password hash not in Unix md5crypt format (missing $1$)!\n");
		return -1;
	}

	const char * second_dollar = hash + 2;
	const char * salt_start = second_dollar + 1;

	const char * third_dollar = strchr(salt_start, '$');

	if (third_dollar == NULL) {
		ERROR("_get_md5crypt_salt: Third dollar sign not found in md5crypt hash string!\n");
		return -1;
	}

	const size_t salt_len = (size_t)(third_dollar - salt_start);

	if (salt_len < UNIX_MD5CRYPT_MINIMUM_SALT_LENGTH || salt_len > UNIX_MD5CRYPT_MAXIMUM_SALT_LENGTH) {
		ERROR("_get_md5crypt_salt: Unix md5crypt salt length of %zu is invalid!\n", salt_len);
		return -1;
	}

	if (salt_len >= salt_buffer_size) {
		ERROR("_get_md5crypt_salt: Salt length of %zu characters larger than output buffer size of %zu characters!\n", salt_len, salt_buffer_size);
		return -1;
	}

	memcpy(salt_buffer, salt_start, salt_len);
	salt_buffer[salt_len] = '\0';

	return 0;
}

static int _try_auth(const char * username, const char * client_response, const char * client_challenge, const char * server_challenge, bool * auth_success) {
	if (username == NULL || client_response == NULL || client_challenge == NULL || server_challenge == NULL || auth_success == NULL) {
		ERROR("_try_auth: Param is null!\n");
		return -1;
	}

	char * hash = NULL;
	if (_get_password_hash(username, SHADOW_FILE, &hash) != 0) {
		ERROR("_try_auth: Failed to fetch password hash for user %s from %s!\n");
		return -1;
	}

	struct md5_context * context = calloc(1, sizeof(struct md5_context));

	if (context == NULL) {
		ERROR("_try_auth: Failed to allocate MD5 context.\n");

		if (hash != NULL) {
			md5_explicit_bzero(hash, strlen(hash));
			free(hash);
			hash = NULL;
		}

		return false;
	}

	md5_init(context);

	md5_update(context, (uint8_t *)(client_challenge), strlen(client_challenge));
	md5_update(context, (uint8_t *)(server_challenge), strlen(server_challenge));
	md5_update(context, (uint8_t *)(hash), strlen(hash));

	if (hash != NULL) {
		md5_explicit_bzero(hash, strlen(hash));
		free(hash);
		hash = NULL;
	}

	uint8_t digest[16] = { 0 };
	md5_digest(digest, context);

	char expected_response[sizeof(digest) * 2 + 1] = { 0 };
	for (uint32_t i = 0; i < sizeof(digest); ++i) {
		snprintf(&expected_response[i * 2], 3, "%02x", digest[i]);
	}

	if (context != NULL) {
		free(context);
		context = NULL;
	}

	*auth_success = strncmp(expected_response, client_response, 32) == 0;

	return 0;
}

static int _generate_server_challenge(char * server_challenge, const uint32_t challenge_buf_size) {
	uint8_t buffer[16] = { 0 };

	if (server_challenge == NULL) {
		ERROR("_generate_server_challenge: Server challenge buffer is null!\n");
		return -1;
	}

	if (challenge_buf_size <= (sizeof(buffer) * 2)) {
		ERROR("_generate_server_challenge: Server challenge buffer is too small!\n");
		return -1;
	}

	FILE * urandom = fopen("/dev/urandom", "r");

	if (urandom == NULL) {
		ERROR("_generate_server_challenge: Failed to open /dev/urandom to create server challenge.\n");
		return -1;
	}

	if (fread(buffer, 1, sizeof(buffer), urandom) != sizeof(buffer)) {
		ERROR("_generate_server_challenge: Failed to read from /dev/urandom to create server challenge.\n");
		fclose(urandom);
		return -1;
	}

	fclose(urandom);

	for (uint32_t i = 0; i < sizeof(buffer); ++i) {
		snprintf(&server_challenge[i * 2], 3, "%02x", buffer[i]);
	}
	server_challenge[sizeof(buffer) * 2] = '\0';

	md5_explicit_bzero(buffer, sizeof(buffer));

	return 0;
}

static bool _orange_cmp_challenge_id(const void * left, const void * right) {
	return (*(uint64_t *)(left)) == (*(uint64_t *)(right));
}

static uint64_t _orange_hash_challenge_id(const void * ptr) {
	return noncryptographic_hash(ptr, sizeof(uint64_t));
}

static int _orange_init_challenges(const struct orange * self) {
	if (self == NULL) {
		ERROR("_orange_init_challenges: Self is null!\n");
		return -1;
	}

	if (self->authentication_state == NULL) {
		ERROR("_orange_init_challenges: Authentication state is null!\n");
		return -1;
	}

	struct orange_hashmap * challenges = NULL;

	if (orange_hashmap_new(&challenges, sizeof(uint64_t), sizeof(struct orange_challenge), _orange_cmp_challenge_id, _orange_hash_challenge_id) != 0) {
		ERROR("_orange_init_challenges: Failed to create new hashmap for challenges!\n");
		return -1;
	}

	self->authentication_state->challenges = challenges;

	return 0;
}

static int _orange_free_challenges(const struct orange * self) {
	if (self == NULL) {
		ERROR("_orange_free_challenges: Self is null!\n");
		return -1;
	}

	if (self->authentication_state == NULL) {
		ERROR("_orange_free_challenges: Authentication state is null!\n");
		return -1;
	}

	if (self->authentication_state->challenges == NULL) {
		ERROR("_orange_free_challenges: Challenge map is null!\n");
		return -1;
	}

	if (orange_hashmap_delete(&self->authentication_state->challenges) != 0) {
		ERROR("_orange_free_lockouts: Failed to delete lockout map!\n");
		return -1;
	}

	return 0;
}

static int _orange_free_challenge(struct orange_challenge ** challenge) {
	if (challenge == NULL || *challenge == NULL) {
		ERROR("_orange_free_challenge: Challenge is null!\n");
		return -1;
	}

	md5_explicit_bzero(*challenge, sizeof(struct orange_challenge));
	free(*challenge);
	*challenge = NULL;

	return 0;
}

static int _load_session_acls(struct orange_session *ses, const char *dir, const char *pat){
	glob_t glob_result;
	char path[255]; 
	if(!dir || !strlen(dir)) dir = getenv("JUCI_ACL_DIR_PATH"); 
	if(!dir) dir = JUCI_ACL_DIR_PATH; 
	DEBUG("loading acl_lists from %s/%s.acl\n", dir, pat);
	snprintf(path, sizeof(path), "%s/%s.acl", dir, pat); 
	glob(path, 0, NULL, &glob_result);
	for(unsigned int i=0;i<glob_result.gl_pathc;++i){
		char *text = _load_file(glob_result.gl_pathv[i]); 
		if(!text) continue; 
		char *cur = text; 	
		int line = 1; 
		while(true){
			char *nl = strchr(cur, '\n'); 
			char *sp = NULL; 
			if(nl) *nl = 0; 
			char *scope = strtok_r(cur, " ", &sp); 
			char *object = strtok_r(NULL, " ", &sp); 
			char *method = strtok_r(NULL, " ", &sp); 
			char *perm = strtok_r(NULL, " ", &sp); 
			if(scope && object && method && perm){
				if(scope[0] == '!'){
					DEBUG("_load_session_acls: revoking session acl '%s %s %s %s'\n", scope + 1, object, method, perm);
					orange_session_revoke(ses, scope + 1, object, method, perm);

					if (orange_session_revoke(ses, scope, object, method, perm) != 0) {
						ERROR("_load_session_acls: Failed to revoke session acl '%s %s %s %s'\n", scope, object, method, perm);
					}
				} else {
					DEBUG("_load_session_acls: granting session acl '%s %s %s %s'\n", scope, object, method, perm);

					if (orange_session_grant(ses, scope, object, method, perm) != 0) {
						ERROR("_load_session_acls: Failed to grant session acl '%s %s %s %s'\n", scope, object, method, perm);
					}
				} 
			} else {
				ERROR("parse error on line %d of %s: expected 4 fields separated by spaces!\n", line, glob_result.gl_pathv[i]); 	
			}
			if(!nl) break; // if this was the last line then we break 
			cur = nl; *cur = '\n'; // restore newline 
			while(*cur != '\n' && *cur != 0) cur++; 
			while(*cur == '\n') cur++; 
			if(*cur == 0) break; 
			line++; 
		}
		free(text); 
	}
	globfree(&glob_result);
	return 0; 
}

struct orange * orange_new(const char * plugin_path, const char * pwfile, const char * acl_path ) {
	LOG("orange_new: Creating new orange state...\n");

	struct orange * self = calloc(1, sizeof(struct orange));
	if (self == NULL) {
		ERROR("orange_new: Failed to allocate new orange context!\n");
		return NULL;
	}

	struct orange_hashmap * users = NULL;
	if (orange_hashmap_new(&users, sizeof(struct orange_string), sizeof(struct orange_user), _cmp_string, _hash_string) != 0) {
		ERROR("orange_new: Failed to create new user map!\n");
		return NULL;
	}

	struct orange_hashmap * sessions = NULL;
	if (orange_hashmap_new(&sessions, sizeof(struct orange_string), sizeof(struct orange_session), _cmp_string, _hash_string) != 0) {
		ERROR("orange_new: Failed to create new session map!\n");
		return NULL;
	}

	self->users = users;
	self->sessions = sessions;

	LOG("orange_new: Creating new authentication state...\n");

	self->authentication_state = calloc(1, sizeof(struct orange_authentication_state));
	assert(self->authentication_state);

	_orange_init_challenges(self);

	LOG("orange_new: Loading users...\n");

	_orange_load_users(self);

	self->plugin_path = strdup(plugin_path);
	self->acl_path = strdup(acl_path);

	assert(self->plugin_path);
	assert(self->acl_path);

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

	LOG("orange_delete: Cleaning up sessions...\n");

	ORANGE_HASHMAP_FOR_EACH_NOT_EMPTY(self->sessions) {
		struct orange_session * session = ORANGE_HASHMAP_GET_INDEX_VALUE(self->sessions, i, struct orange_session);
		if (orange_session_delete(session) != 0) {
			ERROR("orange_delete: Failed to delete session!\n");
		}
	}

	if (orange_hashmap_delete(&self->sessions) != 0) {
		ERROR("orange_delete: Failed to delete session map!\n");
	}

	LOG("orange_delete: Cleaning up users...\n");

	if (orange_hashmap_delete(&self->users) != 0) {
		ERROR("orange_delete: Failed to delete user map!\n");
	}

	LOG("orange_delete: Cleaning up deferred lua call thread...\n");

	if (orange_lua_worker_delete(&self->lua_worker) != 0) {
		ERROR("orange_delete: Failed to delete lua worker!\n");
	}

	if (self->plugin_path != NULL) {
		free(self->plugin_path);
		self->plugin_path = NULL;
	}

	if (self->acl_path != NULL) {
		free(self->acl_path);
		self->acl_path = NULL;
	}

	pthread_mutex_destroy(&self->lock);

	LOG("orange_delete: Cleaning up authentication state...\n");

	if (self->authentication_state != NULL) {
		LOG("orange_delete: Cleaning up %zu pending challenges...\n", self->authentication_state->challenges->size);

		if (_orange_free_challenges(self) != 0) {
			ERROR("orange_delete: Failed to free challenges!\n");
		}

		LOG("orange_delete: Cleaning up lockouts for %zu users...\n", self->authentication_state->lockouts->size);

		if (_orange_free_lockouts(self) != 0) {
			ERROR("orange_delete: Failed to free lockouts!\n");
		}

		free(self->authentication_state);
		self->authentication_state = NULL;
	}

	if (self != NULL) {
		free(self);
		self = NULL;
	}

	_self = NULL;

	LOG("orange_delete: Successfully cleaned up orangerpcd state.\n");
}

bool orange_session_is_valid(struct orange *self, const char *sid){
	pthread_mutex_lock(&self->lock);
	struct orange_session *ses = _find_session(self, sid);
	bool ret = !!ses;
	pthread_mutex_unlock(&self->lock);
	return ret;
}

int orange_get_salt(struct orange * self, const char * username, char * salt, const uint32_t salt_buf_size) {
	if (self == NULL || username == NULL || salt == NULL || salt_buf_size == 0 || self->authentication_state == NULL) {
		ERROR("orange_get_salt: Param is null!\n");
		return -1;
	}

	pthread_mutex_lock(&self->lock);

	// Instead of searching the avl tree to see if the username is valid, we can do an O(1) lookup with the lockout hashmap

	/*
	struct avl_node * user_node = avl_find(&self->users, username);
	if (user_node == NULL) {
		pthread_mutex_unlock(&self->lock);
		return -1;
	}*/

	struct orange_string * username_string = NULL;

	if (orange_string_new(&username_string, username) != 0) {
		ERROR("orange_get_salt: Failed to create new temp username string!\n");
		return -1;
	}

	size_t lockout_idx = 0;

	if (orange_hashmap_find(self->authentication_state->lockouts, username_string, &lockout_idx) != 0) {
		LOG("orange_get_salt: Received login challenge request for user that doesn't exist!\n");

		if (orange_string_delete(&username_string) != 0) {
			ERROR("orange_get_salt: Failed to delete temporary username string!\n");

			pthread_mutex_unlock(&self->lock);

			return -1;
		}

		pthread_mutex_unlock(&self->lock);

		return 1;
	}

	if (orange_string_delete(&username_string) != 0) {
		ERROR("orange_get_salt: Failed to delete temporary username string!\n");

		pthread_mutex_unlock(&self->lock);

		return -1;
	}

	char * hash = NULL;

	if (_get_password_hash(username, SHADOW_FILE, &hash) != 0) {
		ERROR("orange_get_salt: Failed to get password hash for user: %s\n", username);

		pthread_mutex_unlock(&self->lock);

		return -1;
	}

	const int result = _get_md5crypt_salt(hash, salt, salt_buf_size);

	if (hash != NULL) {
		md5_explicit_bzero(hash, strlen(hash));
		free(hash);
		hash = NULL;
	}

	pthread_mutex_unlock(&self->lock);

	return result;
}

static uint64_t _orange_connection_hash(const char * username, const char * peer_id) {
	return noncryptographic_hash(username, strlen(username)) ^ noncryptographic_hash(peer_id, strlen(peer_id));
}

int orange_create_challenge(struct orange * self, const char * username, const char * peer_id, struct orange_challenge ** new_challenge) {
	if (self == NULL) {
		ERROR("orange_create_challenge: Self is null!\n");
		return -1;
	}

	pthread_mutex_lock(&self->lock);

	struct orange_authentication_state * authentication_state = self->authentication_state;

	if (authentication_state == NULL) {
		ERROR("orange_create_challenge: Authentication state is null!\n");
		pthread_mutex_unlock(&self->lock);
		return -1;
	}

	if (authentication_state->challenges == NULL) {
		ERROR("orange_create_challenge: Challenge map is null!\n");
		pthread_mutex_unlock(&self->lock);
		return -1;
	}

	struct orange_hashmap * challenges = authentication_state->challenges;

	if (challenges->size >= ORANGE_MAX_PENDING_CHALLENGES) {
		LOG("orange_create_challenge: Pending login challenge map size reached limit! Clearing all pending login challenges...\n");

		if (orange_hashmap_erase(challenges) != 0) {
			ERROR("orange_create_challenge: Failed to erase pending challenge map!\n");
			pthread_mutex_unlock(&self->lock);
			return -1;
		}
	}

	const uint64_t challenge_id = _orange_connection_hash(username, peer_id);

	size_t challenge_idx = 0;
	if (orange_hashmap_emplace(challenges, &challenge_id, NULL, &challenge_idx) < 0) {
		ERROR("orange_create_challenge: Failed to emplace challenge in map!\n");
		pthread_mutex_unlock(&self->lock);
		return -1;
	}

	struct orange_challenge * challenge = ORANGE_HASHMAP_GET_INDEX_VALUE(challenges, challenge_idx, struct orange_challenge);

	if (challenge == NULL) {
		ERROR("orange_create_challenge: Failed to find challenge slot in map!\n");
		pthread_mutex_unlock(&self->lock);
		return -1;
	}

	if (_generate_server_challenge(challenge->server_challenge, sizeof(challenge->server_challenge)) != 0) {
		ERROR("orange_create_challenge: Failed to generate server challenge!\n");
		pthread_mutex_unlock(&self->lock);
		return -1;
	}

	challenge->timestamp = (uint64_t)(time(NULL));

	*new_challenge = challenge;

	pthread_mutex_unlock(&self->lock);

	return 0;
}

static int _orange_delete_challenge(const struct orange * self, const uint64_t challenge_id) {
	if (self == NULL) {
		ERROR("_orange_delete_challenge: Self is null!\n");
		return -1;
	}

	struct orange_authentication_state * authentication_state = self->authentication_state;

	if (authentication_state == NULL) {
		ERROR("_orange_delete_challenge: Authentication state is null!\n");
		return -1;
	}

	struct orange_hashmap * challenges = authentication_state->challenges;

	if (challenges == NULL) {
		ERROR("_orange_delete_challenge: Challenge map is null!\n");
		return -1;
	}

	if (orange_hashmap_remove(challenges, &challenge_id) != 0) {
		ERROR("_orange_delete_challenge: Failed to remove challenge from map!\n");
		return -1;
	}

	return 0;
}

static int _orange_get_challenge(const struct orange * self, const uint64_t challenge_id, struct orange_challenge ** challenge_out) {
	if (self == NULL) {
		ERROR("orange_get_challenge: Self is null!\n");
		return -1;
	}

	struct orange_authentication_state * authentication_state = self->authentication_state;

	if (authentication_state == NULL) {
		ERROR("orange_get_challenge: Authentication state is null!\n");
		return -1;
	}

	struct orange_hashmap * challenges = authentication_state->challenges;

	if (challenges == NULL) {
		ERROR("_orange_get_challenge: Challenge map is null!\n");
		return -1;
	}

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

		if (_orange_delete_challenge(self, challenge_id) != 0) {
			ERROR("_orange_get_challenge: Failed to delete expired challenge!\n");
			return -1;
		}
	}

	*challenge_out = challenge;

	return 0;
}

int orange_login(struct orange * self, const char * username, const char * client_response, const char * client_challenge, const char * peer_id, struct blob * response_buffer) {
	if (response_buffer == NULL) {
		ERROR("orange_login: Response buffer is null!\n");
		return -1;
	}

	if (self == NULL) {
		ERROR("orange_login: Self is null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	if (username == NULL || client_response == NULL || client_challenge == NULL || peer_id == NULL) {
		ERROR("orange_login: Param is null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	pthread_mutex_lock(&self->lock);

	struct orange_lockout * lockout = NULL;

	if (_orange_get_lockout(self->authentication_state, username, &lockout) != 0) {
		LOG("orange_login: Login attempted for non-existant user!!\n");

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_USER_NOT_FOUND);

		return -1;
	}

	const uint64_t current_timestamp = (uint64_t)(time(NULL));
	if (lockout->lockout_until > current_timestamp) {
		const uint64_t lockout_seconds = lockout->lockout_until - current_timestamp;

		LOG("orange_login: Blocked login attempt for %s. Currently locked out for %llu seconds.\n", username, lockout_seconds);

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_LOGIN_LOCKED_OUT, lockout_seconds);

		return -1;
	}

	_prune_sessions(self);

	const struct orange_string username_string = { .ptr = (char *)(username), .len = strlen(username) };

	size_t user_index = 0;
	if (orange_hashmap_find(self->users, &username_string, &user_index) != 0) {
		ERROR("orange_login: User %s not found!\n", username);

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

	TRACE("orange_login: Generated challenge id. Attempting to fetch challenge\n");

	struct orange_challenge * challenge = NULL;

	if (_orange_get_challenge(self, challenge_id, &challenge) != 0) {
		ERROR("orange_login: Failed to find pending challenge for user %s\n", username);

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_REQUEST);

		return 0;
	}

	TRACE("orange_login: Found challenge for user %s: %s\n", username, challenge->server_challenge);

	bool auth_success = false;

	if (_try_auth(username, client_response, client_challenge, challenge->server_challenge, &auth_success) != 0) {
		ERROR("orange_login: Failed to try authentication for user %s!\n", username);

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	if (auth_success) {
		LOG("orange_login: Login success for user %s\n", username);

		lockout->failed_attempts = 0;
		lockout->lockout_count = 0;

		if (_orange_delete_challenge(self, challenge_id) != 0) {
			ERROR("orange_login: Failed to delete pending challenge for user %s after successful login!\n", username);

			pthread_mutex_unlock(&self->lock);

			orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

			return -1;
		}

		const struct orange_string sid = { .ptr = calloc(1, 33), .len = 32 };
		if (sid.ptr == NULL || orange_session_generate_sid(&sid) != 0) {
			ERROR("orange_login: Failed to create new session ID for user %s\n", username);

			pthread_mutex_unlock(&self->lock);

			orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

			return -1;
		}

		size_t session_idx = 0;
		if (orange_hashmap_emplace(self->sessions, &sid, NULL, &session_idx) != 0) {
			ERROR("orange_login: Failed to add new new session to map!\n", username);

			pthread_mutex_unlock(&self->lock);

			orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

			return -1;
		}

		struct orange_session * session = ORANGE_HASHMAP_GET_INDEX_VALUE(self->sessions, session_idx, struct orange_session);

		if (orange_session_new(user, ORANGE_SESSION_DEFAULT_TIMEOUT, session, &sid) != 0) {
			ERROR("orange_login: Failed to create new session for user %s\n", username);

			pthread_mutex_unlock(&self->lock);

			orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

			return -1;
		}

		struct orange_user_acl * acl;
		orange_user_for_each_acl(user, acl) {
			DEBUG("orange_login: Loading session acl from user profile: %s\n", (const char *)(acl->avl.key));
			_load_session_acls(session, self->acl_path, acl->avl.key);
		}

		blob_put_string(response_buffer, "result");
		const blob_offset_t result_table = blob_open_table(response_buffer);

		blob_put_string(response_buffer, "success");
		blob_put_string(response_buffer, session->sid.ptr);

		blob_close_table(response_buffer, result_table);

		pthread_mutex_unlock(&self->lock);

		return 0;
	}

	LOG("orange_login: Login failed for %s! Attempt %u/5 before lockout.\n", username, lockout->failed_attempts + 1);

	if ((lockout->failed_attempts += 1) >= 5) {
		lockout->failed_attempts = 0;
		lockout->lockout_count += 1;

		if (lockout->lockout_count < (ORANGE_LOCKOUT_BASE_TIME * 3037000499)) {
			const uint64_t lockout_time = ORANGE_LOCKOUT_BASE_TIME * pow(lockout->lockout_count, 2);
			lockout->lockout_until = current_timestamp + lockout_time;

			LOG("orange_login: User %s locked out for %llu seconds due to repeated failed login attempts.\n", username, lockout_time);
		} else {
			lockout->lockout_until = (uint64_t)(-1);
		}
	}

	pthread_mutex_unlock(&self->lock);

	orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_ACCESS_DENIED);

	return 0;
}

int orange_logout(struct orange * self, const char * sid, struct blob * response_buffer) {
	if (response_buffer == NULL) {
		ERROR("orange_logout: Response buffer is null!\n");
		return -1;
	}

	if (self == NULL) {
		ERROR("orange_logout: Self is null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	if (sid == NULL) {
		ERROR("orange_logout: Param is null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	pthread_mutex_lock(&self->lock);

	struct orange_string sid_string = { .ptr = (char *)(sid), .len = strlen(sid) };

	size_t session_idx = 0;
	if (orange_hashmap_find(self->sessions, &sid_string, &session_idx) != 0) {
		ERROR("orange_logout: Can't find session!\n");

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	struct orange_session * session = ORANGE_HASHMAP_GET_INDEX_VALUE(self->sessions, session_idx, struct orange_session);

	orange_session_delete(session);
	pthread_mutex_unlock(&self->lock);

	blob_put_string(response_buffer, "result");
	const blob_offset_t result_table = blob_open_table(response_buffer);

	blob_put_string(response_buffer, "success");
	blob_put_string(response_buffer, "VALID");

	blob_close_table(response_buffer, result_table);

	return 0; 
}

int orange_call(struct orange * self, const char * sid, const char * object, const char * method, const struct orange_message * call_message, struct orange_jsonrpc_response * jsonrpc_response) {
	if (jsonrpc_response == NULL || jsonrpc_response->message == NULL) {
		ERROR("orange_call: Response buffer is null!\n");
		return -1;
	}

	struct blob * response_buffer = &jsonrpc_response->message->buf;

	if (self == NULL || sid == NULL || object == NULL || method == NULL || call_message == NULL) {
		ERROR("orange_call: Param is null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	pthread_mutex_lock(&self->lock);
	
	struct orange_session * session = _find_session(self, sid);
	if (session != NULL) {
		TRACE("orange_call: Found session for request: %s\n", sid);
	} else {
		DEBUG("orange_call: Could not find session for request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_NOT_LOGGED_IN);

		pthread_mutex_unlock(&self->lock); 
		return 0;
	}

	if (strcmp(object, "/juci/ping") == 0) {
		blob_put_string(response_buffer, "result");
		const blob_offset_t table = blob_open_table(response_buffer);

		blob_put_string(response_buffer, "live");
		blob_put_u8(response_buffer, 1);

		blob_close_table(response_buffer, table);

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
		ERROR("orange_call: User %s does not have permission to execute rpc call to method %s from object %s!\n", session->user->username, object, method);

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_PERMISSION_DENIED);

		return 0;
	}

	/* NOTE: 
		some libraries in openwrt are nutoriously hard to use correctly in lua
		when you have multiple lua contexts present in your application.  LUA
		itself is designed to be fully encapsulated, but openwrt libraries are
		completely the opposite. 
		- Example: iwinfo. If you use iwinfo in two lua contexts in the same
		  application, you get wrong information at best - crash at worst. 
		- Proper solution: write libraries so they don't have these issues
		- Plausable solution: do not load any openwrt .so lua plugins in lua
		  scripts and call external processes instead (ubus does it this way)
		- Hackery solution: add a new permission 's' that specifies that this
		  call is 'special' and should run inside the default lua context that
		  was created when the plugin for it was loaded. 
	*/

	pthread_mutex_unlock(&self->lock);

	struct orange_message * lua_message = NULL;

	if (orange_message_clone(call_message, &lua_message) != 0) {
		ERROR("orange_call: Failed to clone call message!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	struct blob_policy message_policy[] = {
		{ .name = "params", .type = BLOB_FIELD_ARRAY, .value = NULL }
	};

	const struct blob_field * blob = blob_field_first_child(blob_head(&lua_message->buf));

	if (blob_field_parse_table_values(blob, message_policy, 1) != 0) {
		ERROR("orange_call: Failed to parse cloned message!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		if (orange_message_delete(&lua_message) != 0) {
			ERROR("orange_call: Failed to delete cloned message!\n");
		}

		return -1;
	}

	if (message_policy[0].value == NULL) {
		ERROR("orange_call: Failed to parse cloned message!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		if (orange_message_delete(&lua_message) != 0) {
			ERROR("orange_call: Failed to delete cloned message!\n");
		}

		return -1;
	}

	const struct blob_field * params = message_policy[0].value;

	struct blob_policy call_policy[] = {
		{ .type = BLOB_FIELD_STRING, .value = NULL }, // sid
		{ .type = BLOB_FIELD_STRING, .value = NULL }, // object
		{ .type = BLOB_FIELD_STRING, .value = NULL }, // method
		{ .type = BLOB_FIELD_TABLE, .value = NULL } // args
	};

	if (blob_field_parse_array_values(params, call_policy, 4) != 0) {
		ERROR("orange_call: Failed to parse cloned message!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		if (orange_message_delete(&lua_message) != 0) {
			ERROR("orange_call: Failed to delete cloned message!\n");
		}

		return -1;
	}

	if (call_policy[0].value == NULL || call_policy[1].value == NULL || call_policy[2].value == NULL || call_policy[3].value == NULL) {
		ERROR("orange_call: Failed to parse cloned message!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		if (orange_message_delete(&lua_message) != 0) {
			ERROR("orange_call: Failed to delete cloned message!\n");
		}

		return -1;
	}

	const struct blob_field * args = call_policy[3].value;

	if (orange_lua_worker_create_task(&self->lua_worker, session, object, method, lua_message, args, jsonrpc_response) != 0) {
		ERROR("orange_call: Failed to create new deferred lua task!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	return 1;
}

int orange_list(struct orange * self, const char * sid, const char * path, struct blob * out) {
	if (self == NULL) {
		ERROR("orange_list: Self is null!\n");
		return -1;
	}

	if (sid == NULL) {
		ERROR("orange_list: Session ID is null!\n");
		return -1;
	}

	if (path == NULL) {
		ERROR("orange_list: Query path is null!\n");
		return -1;
	}

	pthread_mutex_lock(&self->lock);

	struct orange_hashmap * plugin_map = self->lua_worker->plugins;
	if (plugin_map == NULL) {
		ERROR("orange_list: Lua plugin map is null!\n");

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(out, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	blob_put_string(out, "result");
	const blob_offset_t table = blob_open_table(out);

	// ** THIS BREAKS FRONT END AND NEEDS TO BE FIXED! TODO **
/*
	struct orange_session * session = _find_session(self, sid);
	if (session == NULL) {
		DEBUG("orange_list: Invalid session for request. Providing limited methods.\n");

		ORANGE_HASHMAP_FOR_EACH_NOT_EMPTY(plugin_map) {
			struct orange_luaobject * entry = ORANGE_HASHMAP_GET_INDEX_VALUE(plugin_map, i, struct orange_luaobject);

			if (entry == NULL) {
				ERROR("orange_list: Null luaobject in map! Index: %zu. Control: %u\n", i, plugin_map->controls[i]);

				orange_blob_add_jsonrpc_error(out, JSONRPC_ERROR_INTERNAL_ERROR);

				return -1;
			}

			for (size_t j = 0; j < 4; ++j) {
				const char * required_plugins[] = {
					"/uci",
					"/system",
					"/network.interface",
					"/juci/ui"
				};

				if (strcmp(entry->name, required_plugins[j]) == 0) {
					blob_put_string(out, (const char *)(entry->avl.key));
					blob_put_attr(out, blob_field_first_child(blob_head(&entry->signature)));
				}
			}
		}

		blob_close_table(out, table);

		pthread_mutex_unlock(&self->lock);

		return 0;
	}*/

	ORANGE_HASHMAP_FOR_EACH_NOT_EMPTY(plugin_map) {
		struct orange_luaobject * entry = ORANGE_HASHMAP_GET_INDEX_VALUE(plugin_map, i, struct orange_luaobject);

		if (entry == NULL) {
			ERROR("orange_list: Null luaobject in map! Index: %zu. Control: %u\n", i, plugin_map->controls[i]);

			orange_blob_add_jsonrpc_error(out, JSONRPC_ERROR_INTERNAL_ERROR);

			return -1;
		}

		blob_put_string(out, (const char *)(entry->avl.key));
		blob_put_attr(out, blob_field_first_child(blob_head(&entry->signature)));
	}

	blob_close_table(out, table);

	pthread_mutex_unlock(&self->lock);

	return 0;
}

