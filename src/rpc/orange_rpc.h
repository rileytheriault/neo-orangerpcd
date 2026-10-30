/** :ms-top-comment
* FILE ............... src/orange_rpc.h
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
*
* REWRITTEN BY: Riley J. Theriault (she/her)
* EMAIL: rileyjtheriault@gmail.com
*
**/
#pragma once

#include "orange_server.h"
#include <pthread.h>
#include <semaphore.h>

struct orange;

struct orange_rpc_worker_thread {
	struct list_head list;
	struct orange_rpc * self;
	pthread_t thread;
	uint64_t tid;
};

struct orange_peer {
	struct list_head list;

	uint32_t peer_id;
	struct list_head outgoing_response_list;

	pthread_mutex_t lock;
};

struct orange_rpc {
	orange_server_t server;

	struct orange * ctx;
	unsigned long long timeout_us;

	pthread_mutex_t lock;

	struct list_head peers;
	pthread_mutex_t peer_list_lock;

	struct list_head worker_thread_list;

	pthread_cond_t peer_tx_signal;

	int shutdown;
};

#define MAX_INCOMING_MESSAGE_BATCH_SIZE 64
#define ORANGE_RPC_THREAD_COUNT 1

void orange_rpc_init(struct orange_rpc * self, orange_server_t server, struct orange * ctx, unsigned long long timeout_us, unsigned int num_workers);
void orange_rpc_deinit(struct orange_rpc * self);

void orange_rpc_broadcast_event(struct orange_rpc * self, const char * name, const struct blob_field * data);

int orange_rpc_process_requests(struct orange_rpc * self);
