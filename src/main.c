/** :ms-top-comment
*
* REWRITTEN BY: Riley J. Theriault (she/her)
* EMAIL: rileyjtheriault@gmail.com
*
* FILE ............... src/main.c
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

#define _GNU_SOURCE

#include <time.h>
#include <stdio.h>
#include <unistd.h>
#include <signal.h>

#include "blobpack/blob_json_dec_fast.h"
#include "blobpack/blob_json_enc_fast.h"
#include "rpc/orange.h"
#include "rpc/orange_rpc.h"
#include "utils/internal.h"
#include "websocket/orange_ws_server.h"

#include <libubox/blobmsg_json.h>

#ifdef ORANGE_BUILD_STATIC
#include "utils/platform/dl_stubs.h"
#endif

static pthread_mutex_t runlock;
static pthread_cond_t runcond;
static sig_atomic_t running;

#define VERSION "1.0.0"

int orange_debug_level = 0;

static void handle_sigint(int sig) {
	DEBUG("Interrupted!\n"); 
	running = false; 
	pthread_mutex_lock(&runlock); 
	pthread_cond_signal(&runcond); 
	pthread_mutex_unlock(&runlock); 
}

int main(const int argc, char ** argv) {
	running = true; 

	pthread_mutex_init(&runlock, NULL); 
	pthread_cond_init(&runcond, NULL); 

	const char * listen_socket = "ws://127.0.0.1:5303";
	const char * plugin_dir = "/usr/lib/orange/api/";
	const char * acl_dir = "/usr/lib/orange/acl/";
	const char * www_root = "/www";
	const char * index_file = "index.html";

	LOG("neo-orangerpcd v%s\n", VERSION);
	LOG("Lua JSON-RPC over websocket server\n");
	LOG("Rewrite Author & Current Maintainer: Riley Theriault <rileyjtheriault@gmail.com>\n");
	LOG("Original Author: Martin Schröder <mkschreder.uk@gmail.com>\n");

	setlogmask(LOG_UPTO(LOG_INFO)); 
	openlog("neo-orangerpcd", LOG_CONS | LOG_PID | LOG_NDELAY, LOG_LOCAL1);

	const char * json_str = "{\"soymAoB88i\":-9223372036854775808}";
	const size_t json_len = strlen(json_str);

	struct orange_blob blob;
	orange_blob_init(&blob, 0);

	orange_blob_put_json_fast(&blob, json_str, json_len);

	orange_blob_dump(&blob);

	char * json_out = NULL;
	size_t out_len = 0;

	orange_blob_field_to_json_fast(orange_blob_field_first_child(orange_blob_head(&blob)), blob.buf_size, &json_out, &out_len);
	LOG("%s\n", json_out);
	LOG("Encoded JSON length: %zu\n", out_len);

	LOG("ENCODE TEST START\n");
	for (int i = 0; i < 100000; ++i) {
		orange_blob_field_to_json_fast(orange_blob_field_first_child(orange_blob_head(&blob)), blob.buf_size, &json_out, &out_len);
		free(json_out);
	}
	LOG("ENCODE TEST END\n");

	orange_blob_reset(&blob);

	LOG("DECODE TEST START\n");
	for (int i = 0; i < 100000; ++i) {
		orange_blob_put_json_fast(&blob, json_str, json_len);
		orange_blob_reset(&blob);
	}
	LOG("DECODE TEST END\n");
/*
	struct blob_buf b = { 0 };
	blob_buf_init(&b, 0);

	blobmsg_add_json_from_string(&b, json_str);

	LOG("LIBUBOX BLOB ENCODE TEST START\n");
	for (int i = 0; i < 100; ++i) {
		char * json_out = blobmsg_format_json(b.head, true);
		free(json_out);
	}
	LOG("LIBUBOX BLOB ENCODE TEST END\n");

	blob_buf_free(&b);

	LOG("LIBUBOX BLOB DECODE TEST START\n");
	for (int i = 0; i < 100; ++i) {
		blob_buf_init(&b, 0);
		blobmsg_add_json_from_string(&b, json_str);
		blob_buf_free(&b);
	}
	LOG("LIBUBOX BLOB DECODE TEST END\n");*/

	int c = 0;
	while ((c = getopt(argc, argv, "a:l:p:v")) != -1) {
		switch(c) {
			case 'a': {
				acl_dir = optarg;
				break;
			}
			case 'l': {
				listen_socket = optarg;
				break;
			}
			case 'p': {
				plugin_dir = optarg;
				break;
			}
			case 'v': {
				orange_debug_level++;
				break;
			}
			default: {
				break;
			}
		}
	}
	
    orange_server_t server = orange_ws_server_new();
	if (server == NULL) {
		ERROR("main: Failed to create new websocket server!\n");
		return 1;
	}

    if (orange_server_listen(server, listen_socket) != 0) {
    	ERROR("main: Server could not listen on specified socket!\n");
    	orange_server_delete(server);
        return 1;
    }

	signal(SIGINT, handle_sigint); 
	signal(SIGUSR1, handle_sigint); 

	struct orange * app = orange_new(plugin_dir, acl_dir);
	if (app == NULL) {
		ERROR("main: Failed to create new RPC context!\n");
		orange_server_delete(server);
		return 1;
	}

	struct orange_rpc * rpc = NULL;

	if (orange_rpc_new(&rpc, server, app, 5000000UL) != 0) {
		ERROR("main: Failed to initialize RPC thread!\n");
		orange_delete(&app);
		orange_server_delete(server);
		return 1;
	}

	LOG("main: neo-orangerpcd JSON-RPC over websocket server started (%d)\n", getpid());

	pthread_mutex_lock(&runlock);
	pthread_cond_wait(&runcond, &runlock);
	pthread_mutex_unlock(&runlock);

	orange_rpc_delete(&rpc);
	orange_delete(&app);
	orange_server_delete(server);

	LOG("main: neo-orangerpcd JSON-RPC over websocket server exiting (%d)\n", getpid());

	pthread_mutex_destroy(&runlock); 
	pthread_cond_destroy(&runcond); 

	closelog(); 
	return 0; 
}
