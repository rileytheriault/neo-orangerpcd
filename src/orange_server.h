/** :ms-top-comment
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
*
* REWRITTEN BY: Riley J. Theriault (she/her)
* EMAIL: rileyjtheriault@gmail.com
*
**/
#pragma once

#include <inttypes.h>
#include "orange_message.h"

#define UBUS_PEER_BROADCAST (-1)

struct orange_server_api; 
typedef const struct orange_server_api** orange_server_t; 

struct orange_server_api {
	void 	(*destroy)(orange_server_t ptr); 
	int 	(*listen)(orange_server_t ptr, const char *path); 
	int 	(*connect)(orange_server_t ptr, const char *path);
	int 	(*send)(orange_server_t ptr, struct orange_message ** msg);
	int64_t (*recv)(orange_server_t socket, struct orange_message ** incoming_message_list, size_t max_incoming_messages, uint64_t timeout_us);
	void*	(*userdata)(orange_server_t ptr, void *data); 
}; 

#define UBUS_TARGET_PEER (0)
#define UBUS_BROADCAST_PEER (-1)

#define orange_server_delete(sock) {(*sock)->destroy(sock); sock = NULL;} 
#define orange_server_listen(sock, path) (*sock)->listen(sock, path)
#define orange_server_connect(sock, path) (*sock)->connect(sock, path) 
#define orange_server_send(sock, msg) (*sock)->send(sock, msg)
#define orange_server_recv(sock, incoming_message_list, max_incoming_messsages, timeout) (*sock)->recv(sock, incoming_message_list, max_incoming_messsages, timeout)
#define orange_server_get_userdata(sock) (*sock)->userdata(sock, NULL)
#define orange_server_set_userdata(sock, ptr) (*sock)->userdata(sock, ptr)
