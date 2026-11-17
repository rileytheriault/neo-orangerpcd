/** :ms-top-comment
*
* REWRITTEN BY: Riley J. Theriault (she/her)
* EMAIL: rileyjtheriault@gmail.com
*
* FILE ............... src/orange_server.h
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

#include "../rpc/json_rpc.h"

struct orange_server_api; 
typedef const struct orange_server_api ** orange_server_t;

struct orange_srv_ws_client;

struct orange_server_api {
	void 	(*destroy)(orange_server_t ptr); 
	int 	(*listen)(orange_server_t ptr, const char * path);
	int 	(*send)(orange_server_t ptr, const struct orange_jsonrpc_response * response);
	int64_t (*recv)(orange_server_t socket, uint64_t timeout_us, void * rpc, int (*rpc_callback)(void *, struct orange_srv_ws_client *, struct orange_message *));
	void*	(*userdata)(orange_server_t ptr, void * data);
	int		(*get_client_ip)(orange_server_t ptr, uint64_t peer_id, char ** out);
};

#define orange_server_delete(sock) {(*sock)->destroy(sock); sock = NULL;} 
#define orange_server_listen(sock, path) (*sock)->listen(sock, path)
#define orange_server_send(sock, msg) (*sock)->send(sock, msg)
#define orange_server_recv(sock, timeout, rpc, rpc_callback) (*sock)->recv(sock, timeout, rpc, rpc_callback)
#define orange_server_get_userdata(sock) (*sock)->userdata(sock, NULL)
#define orange_server_set_userdata(sock, ptr) (*sock)->userdata(sock, ptr)
#define orange_server_get_client_ip(sock, peer_id, out) (*sock)->get_client_ip(sock, peer_id, out)
