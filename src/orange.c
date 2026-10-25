/** :ms-top-comment
* +-------------------------------------------------------------------------------+
* |                      ____                  _ _     _                          |
* |                     / ___|_      _____  __| (_)___| |__                       |
* |                     \___ \ \ /\ / / _ \/ _` | / __| '_ \                      |
* |                      ___) \ V  V /  __/ (_| | \__ \ | | |                     |
* |                     |____/ \_/\_/ \___|\__,_|_|___/_| |_|                     |
* |                                                                               |
* |               _____           _              _     _          _               |
* |              | ____|_ __ ___ | |__   ___  __| | __| | ___  __| |              |
* |              |  _| | '_ ` _ \| '_ \ / _ \/ _` |/ _` |/ _ \/ _` |              |
* |              | |___| | | | | | |_) |  __/ (_| | (_| |  __/ (_| |              |
* |              |_____|_| |_| |_|_.__/ \___|\__,_|\__,_|\___|\__,_|              |
* |                                                                               |
* |                       We design hardware and program it                       |
* |                                                                               |
* |               If you have software that needs to be developed or              |
* |                      hardware that needs to be designed,                      |
* |                               then get in touch!                              |
* |                                                                               |
* |                            info@swedishembedded.com                           |
* +-------------------------------------------------------------------------------+
*
*                       This file is part of TheBoss Project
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
#include <sys/types.h>
#include <pwd.h>
#include <crypt.h>

#include <pthread.h>

#include "blobpack/blobpack.h"
#include <linux/limits.h>
#if HAVE_UCI_H
#include <uci.h>
#endif

#include "orange.h"
#include "orange_luaobject.h"
#include "orange_lua.h"
#include "orange_user.h"
#include "orange_eq.h"

#include "md5.h"

#include "json_rpc.h"

#define JUCI_ACL_DIR_PATH "/usr/lib/orange/acl/"
#define ORANGE_SESSION_DEFAULT_TIMEOUT (60 * 5)

int orange_debug_level = 0; 

static int _orange_load_plugins(struct orange *self, const char *path, const char *base_path){
    int rv = 0; 
    if(!base_path) base_path = path; 
    DIR *dir = opendir(path); 
    if(!dir){
        ERROR("_orange_load_plugins: Could not open directory %s\n", path);
        return -ENOENT; 
    }
    struct dirent *ent = 0; 
    char fname[PATH_MAX];
    while((ent = readdir(dir))){
        if(strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue; 

        snprintf(fname, PATH_MAX, "%s/%s", path, ent->d_name);
        
        if(ent->d_type == DT_DIR) {
            rv |= _orange_load_plugins(self, fname, base_path);  
        } else  if(ent->d_type == DT_REG || ent->d_type == DT_LNK){
			// TODO: is there a better way to get filename without extension? 
			char *ext = strrchr(fname, '.');  
			if(!ext) continue;

			char *name = fname + strlen(base_path); 
			int len = strlen(name); 
			char *objname = alloca( len + 1 ); 
			assert(objname); 
			strncpy(objname, name, len - strlen(ext)); 

			if(strcmp(ext, ".lua") != 0) continue; 
			objname[len - strlen(ext)] = 0; 

			struct avl_node *node = avl_find(&self->objects, objname); 
			if(node) {
				ERROR("_orange_load_plugins: Trying to load plugin for object that already exists in the directory!\n");
				continue; 
			}

			INFO("_orange_load_plugins: Loading plugin %s of %s at base %s\n", objname, fname, base_path);

			struct orange_luaobject *obj = orange_luaobject_new(objname); 
			if(orange_luaobject_load(obj, fname) != 0){
				ERROR("_orange_load_plugins: Could not load plugin %s\n", fname);
				orange_luaobject_delete(&obj); 
				continue; 
			}
			
			// add to directory
			avl_insert(&self->objects, &obj->avl); 
		}
    }
    closedir(dir); 
    return rv; 
}

// taken from rpcd source code (session.c)
#ifdef HAVE_UCI_H
static void _orange_user_load_acls(struct orange_user *self, struct uci_section *s){
	struct uci_option *o;
	struct uci_element *e, *l;

	uci_foreach_element(&s->options, e){
		o = uci_to_option(e);

		if (o->type != UCI_TYPE_LIST)
			continue;

		if (strcmp(o->e.name, "acls"))
			continue;
		
		uci_foreach_element(&o->v.list, l) {
			orange_user_add_acl(self, l->name); 
		}
	}
}
#endif

static int _orange_allocate_lockouts(const struct orange * self, const uint32_t user_count, struct avl_tree * user_list) {
	if (self == NULL) {
		ERROR("_orange_allocate_lockouts: Self is null!\n");
		return -1;
	}

	if (self->authentication_state == NULL) {
		ERROR("_orange_allocate_lockouts: Authentication state is null!\n");
		return -1;
	}

	struct orange_lockout * lockouts = calloc(user_count, sizeof(struct orange_lockout));

	if (lockouts == NULL) {
		ERROR("_orange_allocate_lockouts: Failed to allocate account lockout list!\n");
		return -1;
	}

	self->authentication_state->lockouts = lockouts;
	self->authentication_state->lockout_tracker_count = user_count;

	DEBUG("_orange_allocate_lockouts: Allocated lockout list for %u users.\n", user_count);

	uint32_t user_index = 0;

	struct orange_user * user = NULL;
	struct orange_user * tmp = NULL;

	avl_for_each_element_safe(user_list, user, avl, tmp) {
		if (user_index >= user_count) {
			ERROR("_orange_allocate_lockouts: Too many users in avl tree!\n");
			return -1;
		}

		if (user == NULL) {
			ERROR("_orange_allocate_lockouts: Null user in avl tree!\n");
			continue;
		}

		self->authentication_state->lockouts[user_index].username = strdup(user->username);
		if (self->authentication_state->lockouts[user_index].username == NULL) {
			ERROR("_orange_allocate_lockouts: Failed to strdup username!\n");
			return -1;
		}

		user_index++;
	}

	return 0;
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

	if (self->authentication_state->lockouts != NULL) {
		for (uint32_t i = 0; i < self->authentication_state->lockout_tracker_count; ++i) {
			if (self->authentication_state->lockouts[i].username != NULL) {
				free(self->authentication_state->lockouts[i].username);
			} else {
				ERROR("_orange_free_lockouts: Null username in lockout list!\n");
			}
		}

		free(self->authentication_state->lockouts);
	}

	self->authentication_state->lockouts = NULL;
	self->authentication_state->lockout_tracker_count = 0;

	return 0;
}

static bool _orange_load_users(struct orange * self) {
#ifdef HAVE_UCI_H

	if (self == NULL) {
		ERROR("_orange_load_users: Self is null!\n");
	}

	static const char * config_name = "orange";
	struct uci_package * p = NULL;
	struct uci_section * s;
	struct uci_element * e;
	struct uci_ptr ptr = { .package = config_name };
	struct uci_context * uci = uci_alloc_context();

	uci_load(uci, ptr.package, &p);

	if (p == NULL) {
		ERROR("_orange_load_users: Could not find config file /etc/config/%s. Not loading any users!\n", config_name);
		return false;
	}

	LOG("_orange_load_users: Loading users from config /etc/config/%s\n", config_name);

	uint32_t user_count = 0;

	uci_foreach_element(&p->sections, e) {
		s = uci_to_section(e);

		if (strcmp(s->type, "login"))
			continue;

		const char * username = s->e.name;

		if (username == NULL) {
			ERROR("_orange_load_users: Username from UCI config is null!\n");

			uci_free_context(uci);

			return false;
		}

		struct orange_user * user = NULL;

		if (orange_user_new(s->e.name, &user) != 0) {
			ERROR("_orange_load_users: Failed to create new orange_user for account %s\n", username);

			uci_free_context(uci);

			return false;
		}

		LOG("_orange_load_users: Loaded user %s from UCI config.\n", username);

		_orange_user_load_acls(user, s);
		avl_insert(&self->users, &user->avl);

		user_count++;
	}

	if (_orange_allocate_lockouts(self, user_count, &self->users) != 0) {
		ERROR("_orange_load_users: Failed to allocate account lockout tracking list.\n");

		uci_free_context(uci);

		return false;
	}

	uci_free_context(uci);
#endif
	return true;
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

	for (uint32_t i = 0; i < authentication_state->lockout_tracker_count; ++i) {
		struct orange_lockout * lockout = &authentication_state->lockouts[i];

		if (lockout == NULL) {
			ERROR("_orange_get_lockout: Null lockout in list!\n");
			return -1;
		}

		if (lockout->username == NULL) {
			ERROR("_orange_get_lockout: Lockout username is null!\n");
			return -1;
		}

		const size_t lockout_username_length = strlen(lockout->username);
		if (lockout_username_length == 0) {
			ERROR("_orange_get_lockout: Lockout username length is 0!\n");
			return -1;
		}

		const size_t shortest_username_length = username_length < lockout_username_length ? username_length : lockout_username_length;

		if (strncmp(lockout->username, username, shortest_username_length)) {
			*out_lockout = lockout;
			return 0;
		}
	}

	ERROR("_orange_get_lockout: Failed to find lockout tracker for user %s!\n", username);

	return -1;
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

static struct orange_session* _find_session(struct orange *self, const char *sid){
	if(!sid || strlen(sid) == 0) return NULL; 
	struct avl_node *id = avl_find(&self->sessions, sid); 	
	if(!id) return NULL;  
	return container_of(id, struct orange_session, avl); 
}

static void _prune_sessions(struct orange * self) {
	struct orange_session * session = NULL;
	struct orange_session * tmp = NULL;

	avl_for_each_element_safe(&self->sessions, session, avl, tmp) {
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
			avl_delete(&self->sessions, &session->avl);
			if (orange_session_delete(&session) != 0) {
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
		sprintf(&expected_response[i * 2], "%02x", digest[i]);
	}

	if (context != NULL) {
		free(context);
		context = NULL;
	}

	*auth_success = strncmp(expected_response, client_response, 32) == 0;

	return 0;
}

static int _generate_challenge_id(const char * username, const char * peer_id, uint8_t * challenge_id, const uint32_t challenge_id_buf_size) {
	if (username == NULL) {
		ERROR("_generate_challenge_id: Username is null!\n");
		return -1;
	}

	if (peer_id == NULL) {
		ERROR("_generate_challenge_id: Socket ID is null!\n");
		return -1;
	}

	if (challenge_id == NULL) {
		ERROR("_generate_challenge_id: Output buffer is null!\n");
		return -1;
	}

	const size_t username_length = strlen(username);
	if (username_length == 0) {
		ERROR("_generate_challenge_id: Username length is 0!\n");
		return -1;
	}

	const size_t peer_id_length = strlen(peer_id);
	if (peer_id == 0) {
		ERROR("_generate_challenge_id: Peer ID length id 0!\n");
		return -1;
	}

	if (challenge_id_buf_size < 16) {
		ERROR("_generate_challenge_id: Challenge ID buffer too small!\n");
		return -1;
	}

	struct md5_context * context = calloc(1, sizeof(struct md5_context));

	if (context == NULL) {
		ERROR("_generate_challenge_id: Failed to allocate MD5 context.\n");
		return -1;
	}

	md5_init(context);

	md5_update(context, (uint8_t *)(username), strlen(username));
	md5_update(context, (uint8_t *)(peer_id), strlen(peer_id));

	md5_digest(challenge_id, context);

	if (context != NULL) {
		free(context);
		context = NULL;
	}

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

static int _orange_new_challenge(const char * username, const char * peer_id, struct orange_challenge ** new_challenge) {
	struct orange_challenge * challenge = calloc(1, sizeof(struct orange_challenge));

	if (challenge == NULL) {
		ERROR("_orange_new_challenge: Failed to allocate new server challenge.\n");
		return -1;
	}

	if (_generate_challenge_id(username, peer_id, challenge->challenge_id, sizeof(challenge->challenge_id)) != 0) {
		ERROR("_orange_new_challenge: Failed to generate challenge ID.\n");

		_orange_free_challenge(&challenge);

		return -1;
	}

	if (_generate_server_challenge(challenge->server_challenge, sizeof(challenge->server_challenge)) != 0) {
		ERROR("_orange_new_challenge: Failed to generate server challenge.\n");

		_orange_free_challenge(&challenge);

		return -1;
	}

	challenge->timestamp = (uint64_t)(time(NULL));
	*new_challenge = challenge;

	return 0;
}

static int _clear_pending_challenges(struct orange_authentication_state * authentication_state) {
	if (authentication_state == NULL) {
		ERROR("_clear_pending_challenges: Cannot clear pending challenges because authentication state is null!\n");
		return -1;
	}

	if (authentication_state->pending_challenges == NULL) {
		ERROR("_clear_pending_challenges: Cannot clear pending challenges because pending challenge list is null!\n");
		return -1;
	}

	for (uint32_t i = 0; i < authentication_state->pending_challenge_count; ++i) {
		if (authentication_state->pending_challenges[i] != NULL) {
			_orange_free_challenge(&authentication_state->pending_challenges[i]);
		}
	}

	if (authentication_state->pending_challenges != NULL) {
		free(authentication_state->pending_challenges);
		authentication_state->pending_challenges = NULL;
	}

	authentication_state->pending_challenges = calloc(ORANGE_PENDING_CHALLENGE_LIST_START_SIZE, sizeof(struct orange_challenge *));
	authentication_state->pending_list_capacity = 0;
	authentication_state->pending_challenge_count = 0;

	if (authentication_state->pending_challenges == NULL) {
		ERROR("_clear_pending_challenges: Failed to reallocate pending challenge list.\n");
		return -1;
	}

	authentication_state->pending_list_capacity = ORANGE_PENDING_CHALLENGE_LIST_START_SIZE;

	return 0;
}

static int _reallocate_pending_challenges(struct orange_authentication_state * authentication_state, const uint32_t new_list_capacity) {
	if (authentication_state == NULL) {
		ERROR("_reallocate_pending_challenges: Cannot reallocate pending challenges because authentication state is null!\n");
		return -1;
	}

	if (authentication_state->pending_challenges == NULL) {
		ERROR("_reallocate_pending_challenges: Cannot reallocate pending challenges because pending challenge list is null!\n");
		return -1;
	}

	if (new_list_capacity > ORANGE_MAX_PENDING_CHALLENGES) {
		LOG("orange_create_challenge: Pending challenge list is full and resizing would exceed size limit. All pre-existing pending challenges will be cleared.\n");

		if (_clear_pending_challenges(authentication_state) != 0) {
			ERROR("orange_create_challenge: Failed to clear pending challenges!\n");
			return -1;
		}

		return 0;
	}

	struct orange_challenge ** new_pending_list = calloc(new_list_capacity, sizeof(struct orange_challenge *));

	if (new_pending_list == NULL) {
		ERROR("orange_create_challenge: Failed to allocate new pending challenge list!\n");
		return -1;
	}

	const uint32_t old_pending_challenge_count = authentication_state->pending_challenge_count;

	authentication_state->pending_challenge_count = 0;
	authentication_state->pending_list_capacity = new_list_capacity;

	const uint64_t current_timestamp = (uint64_t)(time(NULL));

	for (uint32_t i = 0; i < old_pending_challenge_count; ++i) {
		struct orange_challenge * pending_challenge = authentication_state->pending_challenges[i];

		if (pending_challenge == NULL) {
			continue;
		}

		if (current_timestamp - pending_challenge->timestamp >= ORANGE_CHALLENGE_EXPIRATION_TIME) {
			_orange_free_challenge(&authentication_state->pending_challenges[i]);
			continue;
		}

		new_pending_list[authentication_state->pending_challenge_count] = pending_challenge;
		authentication_state->pending_challenge_count++;
	}

	if (authentication_state->pending_challenges != NULL) {
		free(authentication_state->pending_challenges);
		authentication_state->pending_challenges = NULL;
	}

	authentication_state->pending_challenges = new_pending_list;

	return 0;
}

static int _load_session_acls(struct orange_session *ses, const char *dir, const char *pat){
	glob_t glob_result;
	char path[255]; 
	if(!dir || !strlen(dir)) dir = getenv("JUCI_ACL_DIR_PATH"); 
	if(!dir) dir = JUCI_ACL_DIR_PATH; 
	DEBUG("loading acls from %s/%s.acl\n", dir, pat); 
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

void orange_add_user(struct orange *self, struct orange_user **user){
	pthread_mutex_lock(&self->lock); 
	avl_insert(&self->users, &(*user)->avl); 
	*user = NULL; 
	pthread_mutex_unlock(&self->lock); 
}

struct orange* orange_new(const char *plugin_path, const char *pwfile, const char *acl_path ){
	LOG("orange_new: Creating new orange state...\n");

	struct orange *self = calloc(1, sizeof(struct orange));
	assert(self);
	avl_init(&self->objects, avl_strcmp, false, NULL);
	avl_init(&self->sessions, avl_strcmp, false, NULL);
	avl_init(&self->users, avl_strcmp, false, NULL);

	LOG("orange_new: Creating new authentication state...\n");

	self->authentication_state = calloc(1, sizeof(struct orange_authentication_state));
	assert(self->authentication_state);
	self->authentication_state->pending_challenges = calloc(ORANGE_PENDING_CHALLENGE_LIST_START_SIZE, sizeof(struct orange_challenge *));
	assert(self->authentication_state->pending_challenges);

	self->authentication_state->pending_challenge_count = 0;
	self->authentication_state->pending_list_capacity = ORANGE_PENDING_CHALLENGE_LIST_START_SIZE;

	self->authentication_state->lockouts = NULL;
	self->authentication_state->lockout_tracker_count = 0;

	LOG("orange_new: Loading users...\n");

	_orange_load_users(self);

	self->plugin_path = strdup(plugin_path);
	self->acl_path = strdup(acl_path);

	assert(self->plugin_path);
	assert(self->acl_path);

	pthread_mutex_init(&self->lock, NULL);

	_orange_load_plugins(self, self->plugin_path, NULL);

	return self; 
}

void orange_delete(struct orange ** _self) {
	LOG("orange_delete: Cleaning up orange state...\n");

	struct orange *self = *_self;
	struct orange_luaobject *obj, *nobj;
    struct orange_session *ses, *nses;
    struct orange_user *user, *nuser;

	LOG("orange_delete: Cleaning up lua objects...\n");

	avl_remove_all_elements(&self->objects, obj, avl, nobj)
		orange_luaobject_delete(&obj);

	LOG("orange_delete: Cleaning up sessions...\n");

    avl_remove_all_elements(&self->sessions, ses, avl, nses)
		orange_session_delete(&ses);

	LOG("orange_delete: Cleaning up users...\n");

    avl_remove_all_elements(&self->users, user, avl, nuser)
		orange_user_delete(&user);

	if (self->plugin_path != NULL) {
		free(self->plugin_path);
		self->plugin_path = NULL;
	}

	if (self->acl_path != NULL) {
		free(self->acl_path);
		self->acl_path = NULL;
	}

	LOG("orange_delete: Cleaning up pthread mutex...\n");

	pthread_mutex_destroy(&self->lock);

	LOG("orange_delete: Cleaning up authentication state...\n");

	if (self->authentication_state != NULL) {
		if (self->authentication_state->pending_challenges != NULL) {
			LOG("orange_delete: Cleaning up %u pending challenges...\n", self->authentication_state->pending_challenge_count);

			for (uint32_t i = 0; i < self->authentication_state->pending_challenge_count; ++i) {
				if (self->authentication_state->pending_challenges[i] != NULL) {
					_orange_free_challenge(&self->authentication_state->pending_challenges[i]);
				}
			}

			free(self->authentication_state->pending_challenges);
			self->authentication_state->pending_challenges = NULL;
		}

		LOG("orange_delete: Cleaning up lockouts for %u users...\n", self->authentication_state->lockout_tracker_count);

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

	LOG("orange_delete: Successfully cleaned up orange state.\n");
}

bool orange_session_is_valid(struct orange *self, const char *sid){
	pthread_mutex_lock(&self->lock);
	struct orange_session *ses = _find_session(self, sid);
	bool ret = !!ses;
	pthread_mutex_unlock(&self->lock);
	return ret;
}

int orange_get_salt(struct orange * self, const char * username, char * salt, const uint32_t salt_buf_size) {
	pthread_mutex_lock(&self->lock);

	struct avl_node * user_node = avl_find(&self->users, username);
	if (user_node == NULL) {
		pthread_mutex_unlock(&self->lock);
		return -1;
	}

	char * hash = NULL;

	if (_get_password_hash(username, SHADOW_FILE, &hash) != 0) {
		ERROR("Failed to get password hash for user: %s\n", username);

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

	if (authentication_state->pending_challenge_count >= authentication_state->pending_list_capacity) {
		ERROR("orange_create_challenge: Pending challenge count is greater than list capacity!\n");
		pthread_mutex_unlock(&self->lock);
		return -1;
	}

	TRACE("orange_create_challenge: Pending challenges: %u\n", authentication_state->pending_challenge_count);
	TRACE("orange_create_challenge: Pending list capacity: %u\n", authentication_state->pending_list_capacity);

	if (authentication_state->pending_challenges == NULL) {
		ERROR("orange_create_challenge: Pending challenge list is null!\n");

		pthread_mutex_unlock(&self->lock);
		return -1;
	}

	struct orange_challenge * challenge = NULL;

	if (_orange_new_challenge(username, peer_id, &challenge) != 0) {
		ERROR("orange_create_challenge: Failed to create new challenge.\n");
		pthread_mutex_unlock(&self->lock);
		return -1;
	}

	TRACE("orange_create_challenge: Created new challenge for %s: %s\n", username, challenge->server_challenge);

	const uint64_t current_timestamp = (uint64_t)(time(NULL));
	uint32_t gravestones = 0;

	for (uint32_t i = 0; i < authentication_state->pending_challenge_count; ++i) {
		struct orange_challenge * pending_challenge = authentication_state->pending_challenges[i];

		if (pending_challenge == NULL) {
			gravestones++;
			continue;
		}

		if (memcmp(challenge->challenge_id, pending_challenge->challenge_id, sizeof(challenge->challenge_id)) == 0) {
			TRACE("orange_create_challenge: Found existing challenge with matching id, replacing with new challenge.\n");

			_orange_free_challenge(&authentication_state->pending_challenges[i]);

			authentication_state->pending_challenges[i] = challenge;
			*new_challenge = challenge;

			pthread_mutex_unlock(&self->lock);

			return 0;
		}

		if (current_timestamp - pending_challenge->timestamp >= ORANGE_CHALLENGE_EXPIRATION_TIME) {
			TRACE("orange_create_challenge: Deleting expired challenge: %s\n", pending_challenge->server_challenge);

			_orange_free_challenge(&authentication_state->pending_challenges[i]);
			gravestones++;
		}
	}

	if (gravestones >= ORANGE_CHALLENGE_PRUNE_THRESHOLD) {
		DEBUG("orange_create_challenge: Expired challenge count exceeds threshold, pruning list.\n");

		if (_reallocate_pending_challenges(authentication_state, authentication_state->pending_list_capacity) != 0) {
			ERROR("orange_create_challenge: Failed to prune expired challenges!\n");
		}
	}

	if (authentication_state->pending_challenge_count + 1 >= authentication_state->pending_list_capacity) {
		if (authentication_state->pending_list_capacity >= 0x7FFFFFFF) {
			ERROR("orange_create_challenge: Multiplying the pending list capacity by two would overflow a 32 bit unsigned integer!\n");
			return -1;
		}

		const uint32_t new_list_capacity = authentication_state->pending_list_capacity * 2;

		if (_reallocate_pending_challenges(authentication_state, new_list_capacity) != 0) {
			ERROR("orange_create_challenge: Failed to reallocate pending challenge list!\n");
			pthread_mutex_unlock(&self->lock);
			return -1;
		}
	}

	authentication_state->pending_challenges[authentication_state->pending_challenge_count] = challenge;
	authentication_state->pending_challenge_count++;
	*new_challenge = challenge;

	pthread_mutex_unlock(&self->lock);

	return 0;
}

static int _orange_get_challenge(struct orange * self, const uint8_t * challenge_id, struct orange_challenge ** challenge_out) {
	if (self == NULL) {
		ERROR("orange_get_challenge: Self is null!\n");
		return -1;
	}

	struct orange_authentication_state * authentication_state = self->authentication_state;

	if (authentication_state == NULL) {
		ERROR("orange_get_challenge: Authentication state is null!\n");
		return -1;
	}

	const uint32_t pending_challenge_count = authentication_state->pending_challenge_count;
	const uint32_t pending_list_capacity = authentication_state->pending_list_capacity;

	TRACE("orange_get_challenge: Pending challenges: %u\n", pending_challenge_count);
	TRACE("orange_get_challenge: Pending list capacity: %u\n", pending_list_capacity);

	if (pending_challenge_count >= pending_list_capacity) {
		ERROR("orange_get_challenge: Pending challenge count is greater than list capacity!\n");
		return -1;
	}

	if (pending_challenge_count == 0) {
		DEBUG("orange_get_challenge: Failed to fetch pending challenge because list is empty!\n");
		return -1;
	}

	if (authentication_state->pending_challenges == NULL) {
		ERROR("orange_get_challenge: Pending challenge list is null!\n");
		return -1;
	}

	const uint64_t current_timestamp = (uint64_t)(time(NULL));

	for (uint32_t i = 0; i < pending_challenge_count; ++i) {
		struct orange_challenge * pending_challenge = authentication_state->pending_challenges[i];

		if (pending_challenge == NULL) {
			continue;
		}

		if (current_timestamp - pending_challenge->timestamp > ORANGE_CHALLENGE_EXPIRATION_TIME) {
			TRACE("orange_get_challenge: Deleting expired challenge: %s\n", pending_challenge->server_challenge);

			_orange_free_challenge(&authentication_state->pending_challenges[i]);
			continue;
		}

		if (memcmp(challenge_id, pending_challenge->challenge_id, sizeof(pending_challenge->challenge_id)) == 0) {
			TRACE("orange_get_challenge: Found matching challenge: %s\n", pending_challenge->server_challenge);

			*challenge_out = pending_challenge;
			return 0;
		}
	}

	return -1;
}

static int _orange_delete_challenge(struct orange * self, const uint8_t * challenge_id) {
	if (self == NULL) {
		ERROR("orange_delete_challenge: Self is null!\n");
		return -1;
	}

	struct orange_authentication_state * authentication_state = self->authentication_state;

	if (authentication_state == NULL) {
		ERROR("orange_delete_challenge: Authentication state is null!\n");
		return -1;
	}

	const uint32_t pending_challenge_count = authentication_state->pending_challenge_count;
	const uint32_t pending_list_capacity = authentication_state->pending_list_capacity;

	TRACE("orange_delete_challenge: Pending challenges: %u\n", pending_challenge_count);
	TRACE("orange_delete_challenge: Pending list capacity: %u\n", pending_list_capacity);

	if (pending_challenge_count >= pending_list_capacity) {
		ERROR("orange_delete_challenge: Pending challenge count is greater than list capacity!\n");
		return -1;
	}

	if (pending_challenge_count == 0) {
		DEBUG("orange_delete_challenge: Failed to fetch pending challenge because list is empty!\n");
		return -1;
	}

	if (authentication_state->pending_challenges == NULL) {
		ERROR("orange_delete_challenge: Pending challenge list is null!\n");
		return -1;
	}

	const uint64_t current_timestamp = (uint64_t)(time(NULL));
	uint32_t gravestones = 0;
	int status_code = -1;

	for (uint32_t i = 0; i < pending_challenge_count; ++i) {
		struct orange_challenge * pending_challenge = authentication_state->pending_challenges[i];

		if (pending_challenge == NULL) {
			gravestones++;
			continue;
		}

		if (memcmp(challenge_id, pending_challenge->challenge_id, sizeof(pending_challenge->challenge_id)) == 0) {
			TRACE("orange_delete_challenge: Deleting challenge: %s\n", pending_challenge->server_challenge);

			_orange_free_challenge(&authentication_state->pending_challenges[i]);
			gravestones++;
			status_code = 0;
			break;
		}

		if (current_timestamp - pending_challenge->timestamp > ORANGE_CHALLENGE_EXPIRATION_TIME) {
			TRACE("orange_delete_challenge: Deleting expired challenge: %s\n", pending_challenge->server_challenge);

			_orange_free_challenge(&authentication_state->pending_challenges[i]);
			gravestones++;
		}
	}

	if (gravestones >= ORANGE_CHALLENGE_PRUNE_THRESHOLD) {
		DEBUG("orange_delete_challenge: Expired challenge count exceeds threshold, pruning list.\n");

		if (_reallocate_pending_challenges(authentication_state, authentication_state->pending_list_capacity) != 0) {
			ERROR("orange_delete_challenge: Failed to prune expired challenges!\n");
		}
	}

	return status_code;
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

	_prune_sessions(self);

	struct avl_node * node = avl_find(&self->users, username);

	if (node == NULL) {
		DEBUG("orange_login: User %s not found!\n", username);

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_USER_NOT_FOUND);

		return 0;
	}

	struct orange_user * user = container_of(node, struct orange_user, avl);

	if (user == NULL) {
		ERROR("orange_login: User is null!\n");

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	struct orange_lockout * lockout = NULL;

	if (_orange_get_lockout(self->authentication_state, username, &lockout) != 0) {
		ERROR("orange_login: Failed to get lockout tracker for user %s!\n", username);

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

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

	DEBUG("orange_login: Trying authentication for user: %s\n", username);

	uint8_t challenge_id[16];
	if (_generate_challenge_id(username, peer_id, challenge_id, sizeof(challenge_id)) != 0) {
		ERROR("orange_login: Failed to generate pending challenge id!\n");

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	DEBUG("orange_login: Generated challenge id. Attempting to fetch challenge\n");

	struct orange_challenge * challenge = NULL;

	if (_orange_get_challenge(self, challenge_id, &challenge) != 0) {
		ERROR("orange_login: Failed to find pending challenge for user %s\n", username);

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_REQUEST);

		return 0;
	}

	DEBUG("orange_login: Found challenge for user %s: %s\n", username, challenge->server_challenge);

	bool auth_success = false;

	if (_try_auth(username, client_response, client_challenge, challenge->server_challenge, &auth_success) != 0) {
		ERROR("orange_login: Failed to try authentication for user %s!\n", username);

		md5_explicit_bzero(challenge_id, sizeof(challenge_id));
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

			md5_explicit_bzero(challenge_id, sizeof(challenge_id));
			pthread_mutex_unlock(&self->lock);

			orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

			return -1;
		}

		md5_explicit_bzero(challenge_id, sizeof(challenge_id));

		struct orange_session * session = NULL;

		if (orange_session_new(user, ORANGE_SESSION_DEFAULT_TIMEOUT, &session) != 0) {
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

		if(avl_insert(&self->sessions, &session->avl) != 0){
			ERROR("orange_login: Could not insert session!\n");

			orange_session_delete(&session);
			pthread_mutex_unlock(&self->lock);

			orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

			return -1;
		}

		blob_put_string(response_buffer, "result");
		const blob_offset_t result_table = blob_open_table(response_buffer);

		blob_put_string(response_buffer, "success");
		blob_put_string(response_buffer, session->sid.hash);

		blob_close_table(response_buffer, result_table);

		pthread_mutex_unlock(&self->lock);

		return 0;
	}

	md5_explicit_bzero(challenge_id, sizeof(challenge_id));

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

	struct avl_node * node = avl_find(&self->sessions, sid);

	if (node == NULL) {
		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return 0;
	}

	struct orange_session * session = container_of(node, struct orange_session, avl);
	avl_delete(&self->sessions, node);

	orange_session_delete(&session);
	pthread_mutex_unlock(&self->lock);

	blob_put_string(response_buffer, "result");
	const blob_offset_t result_table = blob_open_table(response_buffer);

	blob_put_string(response_buffer, "success");
	blob_put_string(response_buffer, "VALID");

	blob_close_table(response_buffer, result_table);

	return 0; 
}

int orange_call(struct orange * self, const char * sid, const char * object, const char * method, const struct blob_field * args, struct blob * response_buffer) {
	if (response_buffer == NULL) {
		ERROR("orange_call: Response buffer is null!\n");
		return -1;
	}

	if (self == NULL || sid == NULL || object == NULL || method == NULL || args == NULL) {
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

	struct avl_node * object_avl = avl_find(&self->objects, object);

	if (object_avl == NULL) {
		ERROR("orange_call: Object not found: %s\n", object);

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_METHOD_NOT_FOUND);

		return -1;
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
	
	size_t fnsize = strlen(self->plugin_path) + strlen(object) + 6; 
	char *fname = alloca(fnsize); 
	snprintf(fname, fnsize, "%s/%s.lua", self->plugin_path, object); 

	INFO("orange_call: Loading lua object %s from %s...\n", object, fname);

	struct orange_luaobject *obj; 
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
	bool do_free = false; 

	// FIXME: enusre that lua scripts do not use unsafe libraries and remove this 's' permission..

	bool session_has_s_permission = false;

	if (orange_session_access(session, "rpc", object, method, "s", &session_has_s_permission) != 0) {
		ERROR("orange_call: Failed to check if session has 's' permission for method %s from object %s!\n", method, object);

		pthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	if (session_has_s_permission) {
		obj = container_of(object_avl, struct orange_luaobject, avl);
		DEBUG("orange_call: Running method %s in default lua object %s\n", method, obj->name);
	} else {
		obj = orange_luaobject_new(object); 
		if(orange_luaobject_load(obj, fname) != 0){
			ERROR("orange_call: Could not load plugin %s\n", fname);

			orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_BACKEND_LUA_LOADING_ERROR);

			orange_luaobject_delete(&obj);

			pthread_mutex_unlock(&self->lock);

			return -ENOENT; 
		}
		do_free = true; 
	}

	// From here onwards we do not use anything inside self!
	// so we enable concurrency and run the actual backend script
	pthread_mutex_unlock(&self->lock); 

	const int ret = orange_luaobject_call(obj, session, method, args, response_buffer);

	if (do_free) {
		orange_luaobject_delete(&obj);
	}

	return ret;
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


	// ** THIS BREAKS FRONT END AND NEEDS TO BE FIXED! TODO **

	/*
	struct orange_session * session = _find_session(self, sid);

	if (session == NULL && false) {
		DEBUG("orange_list: Invalid session for request. Providing limited methods.\n");

		blob_put_string(out, "result");
		const blob_offset_t table = blob_open_table(out);

		struct orange_luaobject * entry = NULL;
		struct orange_luaobject * tmp = NULL;

		avl_for_each_element_safe(&self->objects, entry, avl, tmp) {
			if (entry == NULL) {
				ERROR("orange_list: Null jsonrpc object in avl tree!\n");

				orange_blob_add_jsonrpc_error(out, JSONRPC_ERROR_INTERNAL_ERROR);

				return -1;
			}

			const char * uci_config_object_name = "/uci";
			const size_t uci_config_object_name_length = strlen(uci_config_object_name);

			const size_t object_name_length = strlen(entry->name);
			const size_t shortest_name_length = object_name_length < uci_config_object_name_length ? object_name_length : uci_config_object_name_length;

			TRACE("orange_list: uci_config_object_name_length: %zu & object_name_length: %zu & shortest_name_length: %zu\n", uci_config_object_name_length, object_name_length, shortest_name_length);

			if (strncmp(entry->name, uci_config_object_name, shortest_name_length) == 0) {
				blob_put_string(out, (const char *)(entry->avl.key));
				blob_put_attr(out, blob_field_first_child(blob_head(&entry->signature)));
			}
		}

		blob_close_table(out, table);

		pthread_mutex_unlock(&self->lock);

		return -1;
	}*/

	blob_put_string(out, "result");
	const blob_offset_t table = blob_open_table(out);

	struct orange_luaobject * entry = NULL;

	avl_for_each_element(&self->objects, entry, avl) {
		if (entry == NULL) {
			ERROR("orange_list: Null luaobject in avl tree!\n");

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

