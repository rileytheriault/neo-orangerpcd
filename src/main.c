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

	const char * json_str = "{\"721f7WLtW6\":{\"GL6Ac8jGsi\":{\"phJsAB5PSw\":[8834771414238749790,7104668106052764243,3898930625559118325,6324384812119853207,989389431942581191,8810770516988815244,884066455237058801,7590907972408829458,862887551018669280,7005739974914502508],\"yX4iMoBjDv\":[\"59MSnbHomc\",\"Uxe91UiewT\",\"FJQS9kU1XW\",\"vv319DEgwy\",\"H8goaJ1kr7\",\"vX11LCXqLH\",\"POs8Q8Av10\",\"0ryY1Lb6iT\",\"RasxITRQpx\",\"H5SqoH4OCk\"]},\"v2ioiWQ7eo\":{\"wpgxUlSxsn\":[8994367004307291037,7870780660973966470,9125723153703344777,5543420179869570504,5544969242023166825,7255555715864868261,6093187576928181453,6348374705330471302,4737829447944217726,6843513818070098258],\"KM9Yd46iAK\":[\"aboIbXN5wn\",\"QcHq15hhOb\",\"W6aTQTkVJM\",\"IzsJWG8JaZ\",\"bY6L3pjQFO\",\"3I8Z1iCgU2\",\"NvFBFkXso2\",\"eEaS8ipHJO\",\"0ffDjjUkiE\",\"8ZSWMfpecC\"]},\"9pKBU7xCgt\":{\"tRuWJSxfwR\":[8276827509771236156,5942637128245235106,3704122478298008160,2740590567887773748,8487746876078207502,4859144259909073803,8715909469707794578,575066678339207426,7331096178036400487,6322965896010280557],\"mU3KAqd0Hz\":[\"mA9Z1lpL1d\",\"p4V53d2wll\",\"5NjbINWNL4\",\"XLZK4clzjR\",\"Vfd9YQdoJM\",\"D9tJpX3wwL\",\"b87kWYTWrT\",\"ySayKTYNZA\",\"nI8W4MhwAj\",\"kzHR3iQaK0\"]}},\"vM0577wApW\":{\"hS3CoJePU3\":{\"lNMdL327Ob\":[3407891591225757661,7714193900425781017,2963747229688383846,1794763792835384146,3297985561379650090,7282387363619260687,5213601089076223034,3105340637218917807,6943265623727831600,6728661050194994665],\"nZ6Nz6Y1dq\":[\"Z0r55HAQ2h\",\"aL82Csse4Z\",\"ukPVfn4Iwa\",\"pMN9gzi0Q7\",\"qjyaaaj6tX\",\"6SjB1Z60yt\",\"rRWaDk9Gu9\",\"SqSKiaEYov\",\"XBE3Ofq7dl\",\"q7WuvlqkQp\"]},\"mhroisUivj\":{\"cOjLr7BGAF\":[5843098876582200853,4853933332167187910,6456182300570901858,7210588180587129227,7917901627543558251,8825528592051654009,7923709767265979142,5097157629000354968,8292596256284066974,687943508001524347],\"HSqLHbJvvO\":[\"cI7bfMrYuE\",\"o9ybhxxRa8\",\"K4HDsi7YXf\",\"zpcI7VTzZ8\",\"GYtlO7IBZb\",\"kFYQ82yGbs\",\"19F5MnKX2F\",\"YMctgyBQJo\",\"xY0j90NZZJ\",\"p7KySQQaUB\"]},\"xuG0koIvQK\":{\"CbkPQCeo3y\":[5678906330685001129,5162464808545945345,8496137118423221092,6420119521360400628,1849227129032254459,64828603986145709,2035790233243624569,7049770035791922475,1067802818110352145,1351419391522613958],\"Tg6sJVj8q6\":[\"AzONZ01ca3\",\"7NmpOPbWaX\",\"ADR0i51tyf\",\"d6U3lM5mxa\",\"bJrcs767J3\",\"buoTqUggNn\",\"wzoDZVz9Ed\",\"Nyb5kj7Ooi\",\"2GB1zLHXGL\",\"YRGIUPnUBJ\"]}},\"onafgMXBJp\":{\"vvQFTuFaVB\":{\"LDxVPOKbBu\":[8393348518571996452,1018932680799690279,9159491538898804759,99020829153177041,653109447028489974,7389104586208530423,4978456831422185482,2904825827537026177,91534084782315465,402408135135811307],\"FeYONnUM9n\":[\"JSlsnIKWyp\",\"9JlV2wDw2T\",\"Gx4bb4ZKpK\",\"ewQMpj2Ivs\",\"lgAyIftrrr\",\"xqwCBurMf3\",\"wD9FszzbvH\",\"mumvwYyoLs\",\"Lj9Kmz9P6d\",\"n012AeGSSt\"]},\"0UG14lRtnU\":{\"Q2teDYyiPy\":[7340267869746227831,2752861072773415679,3398202641493603240,8800761371048990676,232619575019798712,5212527275939205121,569340748297933013,3389309636066212622,6266955469564108904,7320233179228976870],\"9jf2RXphQP\":[\"hHOdwy2gRx\",\"tQn5gELM0f\",\"fukVe1JnQc\",\"Wa13l53lHe\",\"zyQZlPzR5Z\",\"iDTaQmvsjg\",\"xXPbYZ0KXB\",\"gHylhudZPE\",\"UPv7ZHFSCg\",\"zMRQt9Dmml\"]},\"2T0PtMfaDb\":{\"KHRUQALRY8\":[6411404409515700497,5088614960135813461,4776208074016356312,4251182093727804591,7515254583184540243,6038857416009958500,4286585214700262763,8759455546927563808,5283165055742578733,8290154116671398941],\"SX1lHSXmh0\":[\"K8YELBrTEl\",\"GwuYTYp61o\",\"kvOQ1VZiW6\",\"nWNhyBJL0o\",\"1a9lTDsjga\",\"WFeqVQS60s\",\"NifjjgiSsJ\",\"Bn3EUnqJKQ\",\"NJRIDqOCq4\",\"QZ64VOx5WY\"]}}}";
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
	for (int i = 0; i < 1000; ++i) {
		orange_blob_field_to_json_fast(orange_blob_field_first_child(orange_blob_head(&blob)), blob.buf_size, &json_out, &out_len);
		free(json_out);
	}
	LOG("ENCODE TEST END\n");

	orange_blob_reset(&blob);

	LOG("DECODE TEST START\n");
	for (int i = 0; i < 1000; ++i) {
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
