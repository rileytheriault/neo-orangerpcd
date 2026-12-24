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

#ifndef ORANGERPCD_ORANGE_H
#define ORANGERPCD_ORANGE_H

#include <grp.h>
#include <pthread.h>

#include "orange_rpc_worker.h"
#include "blobpack/orange_blob.h"
#include "websocket/orange_server.h"

#define ORANGE_SERVER_CHALLENGE_LENGTH 64

struct orange_challenge {
	char server_challenge[72];
	uint64_t timestamp;
};

struct orange_lockout {
	uint32_t failed_attempts;
	uint64_t lockout_count;
	uint64_t lockout_until;
};

struct orange_authentication_state {
	struct orange_hashmap challenges;
	struct orange_hashmap lockouts;
	uint8_t server_seed[32];
};

struct orange {
	pthread_mutex_t lock;
	struct orange_hashmap users;
	struct orange_hashmap groups;
	struct orange_hashmap sessions;
	struct orange_authentication_state authentication_state;

	struct orange_rpc_worker * rpc_worker;

	char * plugin_path;
	char * acl_path;
	size_t num_threads;
};

struct orange_rpc_config {
	const char * plugin_path;
	const char * acl_path;
	size_t num_threads;
};

enum orange_shadow_hash_type {
	ORANGE_SHADOW_HASH_TYPE_MD5CRYPT = 0,
	ORANGE_SHADOW_HASH_TYPE_SHA256CRYPT = 1,
	ORANGE_SHADOW_HASH_TYPE_SHA512CRYPT = 2
};

struct orange * orange_new(const struct orange_rpc_config * config);
void orange_delete(struct orange ** _self);

int orange_init_rpc_worker(struct orange * self, orange_server_t websocker_server);

struct orange_user * orange_get_user(struct orange * self, const char * username);
struct orange_group * orange_get_group(struct orange * self, gid_t gid);

int orange_challenge(struct orange * self, const char * username, uint64_t peer_id, struct orange_blob * blob);
int orange_login(struct orange * self, const char * username, const char * client_response, const char * client_challenge,
	const char * totp_response, uint64_t peer_id, struct orange_blob * response_buffer);
int orange_logout(struct orange * self, const char * sid, struct orange_blob * blob);

int orange_call(struct orange * self, struct orange_blob * args_blob, const char * sid,
				const struct orange_blob_field * object, const struct orange_blob_field * method,
			    const struct orange_blob_field * args, struct orange_jsonrpc_response * response);

int orange_list(struct orange * self, const char * sid, const char * filter, struct orange_blob * blob);

#endif