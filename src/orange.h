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

#include "blobpack/blobpack.h"
#include <utype/avl.h>
#include <utype/avl-cmp.h>
#include <pthread.h>

#include "orange_session.h"
#include "json_check.h"

#include "orange_lua_worker.h"

struct orange_challenge {
	uint8_t challenge_id[16];
	char server_challenge[40];
	uint64_t timestamp;
};

struct orange_lockout {
	char * username;
	uint32_t failed_attempts;
	uint64_t lockout_count;
	uint64_t lockout_until;
};

struct orange_authentication_state {
	struct orange_challenge ** pending_challenges;
	uint32_t pending_challenge_count;
	uint32_t pending_list_capacity;

	struct orange_lockout * lockouts;
	uint32_t lockout_tracker_count;
};

#define SHADOW_FILE "/etc/shadow"

#define ORANGE_PENDING_CHALLENGE_LIST_START_SIZE 16
#define ORANGE_MAX_PENDING_CHALLENGES 128
#define ORANGE_CHALLENGE_EXPIRATION_TIME 5
#define ORANGE_CHALLENGE_PRUNE_THRESHOLD 16

#define ORANGE_LOCKOUT_BASE_TIME 90
#define ORANGE_LOCKOUT_MAX_ATTEMPTS 5

struct orange {
	struct avl_tree objects;
	struct avl_tree sessions;
	struct avl_tree users;

	char *plugin_path;
	char *acl_path;

	pthread_mutex_t lock;

	struct orange_authentication_state * authentication_state;

	struct orange_lua_worker * lua_worker;
};

struct orange* orange_new(const char * plugin_path, const char * pwfile, const char * acl_dir);
void orange_delete(struct orange ** _self);

int orange_init_lua_worker(struct orange * self, orange_server_t websocker_server);

void orange_add_user(struct orange * self, struct orange_user ** user);

int orange_get_salt(struct orange * self, const char * username, char * salt, uint32_t salt_buf_size);
int orange_create_challenge(struct orange * self, const char * username, const char * peer_id, struct orange_challenge ** new_challenge);

int orange_login(struct orange * self, const char * username, const char * client_response, const char * client_challenge, const char * peer_id, struct blob * response_buffer);
int orange_logout(struct orange * self, const char * sid, struct blob * response_buffer);
bool orange_session_is_valid(struct orange * self, const char * sid);
//struct orange_session* orange_find_session(struct orange *self, const char *sid); 
int orange_list(struct orange * self, const char * sid, const char * path, struct blob * out);

int orange_call(struct orange * self, const char * sid, const char * object, const char * method, struct orange_message * call_message, const struct blob_field * args, struct orange_jsonrpc_response * jsonrpc_response);
  

