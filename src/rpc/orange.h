/** :ms-top-comment
*
* REWRITTEN BY: Riley J. Theriault (she/her)
* EMAIL: rileyjtheriault@gmail.com
*
* FILE ............... src/orange.h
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
#pragma once

#include <pthread.h>

#include <utype/avl.h>

#include "orange_session.h"
#include "../lua/orange_lua_worker.h"
#include "../utils/string.h"

struct orange_challenge {
	char server_challenge[72];
	uint64_t timestamp;
};

struct orange_lockout {
	struct orange_string * username;
	uint32_t failed_attempts;
	uint64_t lockout_count;
	uint64_t lockout_until;
};

struct orange_authentication_state {
	struct orange_hashmap * challenges;
	struct orange_hashmap * lockouts;
};

#define ORANGE_SHADOW_FILE "/etc/shadow"

/*
 *	WARNING: The MD5 message-digest algorithm is not cryptographically secure!
 *	This option only exists to maintain compatability with the front-end from SmartOS
 */
#define ORANGE_ALLOW_MD5_AUTHENTICATION 1

#define ORANGE_MIN_CLIENT_CHALLENGE_LENGTH 32
#define ORANGE_MAX_CLIENT_CHALLENGE_LENGTH 64

#define ORANGE_MAX_PENDING_CHALLENGES 128
#define ORANGE_CHALLENGE_EXPIRATION_TIME 5

#define ORANGE_LOCKOUT_BASE_TIME 90
#define ORANGE_LOCKOUT_MAX_ATTEMPTS 5

struct orange {
	struct orange_hashmap * users;
	struct orange_hashmap * sessions;

	char * plugin_path;
	char * acl_path;

	pthread_mutex_t lock;

	struct orange_authentication_state * authentication_state;

	struct orange_lua_worker * lua_worker;
};

enum orange_shadow_hash_type {
	ORANGE_SHADOW_HASH_TYPE_MD5CRYPT = 0,
	ORANGE_SHADOW_HASH_TYPE_SHA512CRYPT = 1
};

struct orange* orange_new(const char * plugin_path, const char * acl_dir);
void orange_delete(struct orange ** _self);

int orange_init_lua_worker(struct orange * self, orange_server_t websocker_server);

int orange_get_salt(struct orange * self, const char * username, char * salt, uint32_t salt_buf_size, enum orange_shadow_hash_type * hash_type);
int orange_create_challenge(struct orange * self, const char * username, uint64_t peer_id, struct orange_challenge ** new_challenge);

int orange_login(struct orange * self, const char * username, const char * client_response, const char * client_challenge,
	const char * totp_response, uint64_t peer_id, struct orange_blob * response_buffer);
int orange_logout(struct orange * self, const char * sid, struct orange_blob * response_buffer);

int orange_call(struct orange * self, const char * sid, const char * object, const char * method, const struct orange_blob_field * args,
	struct orange_jsonrpc_response * jsonrpc_response);

int orange_list(struct orange * self, const char * sid, const char * path, struct orange_blob * out);

