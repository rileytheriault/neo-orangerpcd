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
* FILE ............... src/orange_ws_server.c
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
#include "orange_ws_server.h"

#include "mimetypes.h"
#include <utype/list.h>
#include <utype/avl.h>
#include <utype/utils.h>
#include <libwebsockets.h>
#include <pthread.h>
#include <assert.h>
#include <limits.h>
#include <sys/prctl.h>

#include <libusys/usock.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <unistd.h>
#include <fcntl.h>
#include <poll.h>

#include "orange.h"
#include "orange_id.h"
#include "internal.h"
#include "json_check.h"
#include "util.h"

#include "blobpack/blobpack.h"

#include "json_rpc.h"

struct lws_context; 
struct orange_srv_ws {
	struct lws_context *ctx; 
	struct lws_protocols *protocols; 
	struct avl_tree clients; 
	//struct blob buf; 
	const struct orange_server_api *api; 
	bool shutdown; 
	pthread_t thread; 
	pthread_mutex_t lock; 
	pthread_mutex_t qlock; 
	pthread_cond_t rx_ready;
	const char *www_root; 
	void *user_data; 
	JSON_check jc;

	uint64_t rx_window_tracker;
	uint64_t rx_window_tracker_last_reset;
	pthread_mutex_t rx_window_lock;
	bool logged_overload;
};

#define MAX_RX_WINDOW 60
#define RX_WINDOW_RESET_INTERVAL 2

#define RX_QUEUE_SIZE_LIMIT 256
#define TX_QUEUE_SIZE_LIMIT 50

struct orange_srv_ws_client {
	struct orange_id id;

	struct list_head rx_queue;
	uint64_t rx_queue_size;

	struct list_head tx_queue;
	uint64_t tx_queue_size;

	struct orange_message * msg; // incoming message
	struct lws * wsi;

	char buffer[32768]; 
	int buffer_start; 

	bool disconnect;
	
	pthread_mutex_t lock;
}; 

struct orange_srv_ws_frame {
	struct list_head list; 
	uint8_t *buf; 
	int len; 
	int sent_count; 
}; 

static bool url_scanf(const char *url, char *proto, char *host, int *port, char *page){
    if (sscanf(url, "%99[^:]://%99[^:]:%i/%199[^\n]", proto, host, port, page) == 4) return true;
    if (sscanf(url, "%99[^:]://%99[^/]/%199[^\n]", proto, host, page) == 3) return true;
    if (sscanf(url, "%99[^:]://%99[^:]:%i[^\n]", proto, host, port) == 3) return true;
    if (sscanf(url, "%99[^:]://%99[^\n]", proto, host) == 2) return true;
    return false;                       
}

static int _orange_srv_ws_frame_new(const struct blob_field * message, struct orange_srv_ws_frame ** out) {
	if (message == NULL) {
		ERROR("_orange_srv_ws_frame_new: Message is null!\n");
		return -1;
	}

	if (out == NULL) {
		ERROR("_orange_srv_ws_frame_new: Param is null!\n");
		return -1;
	}

	struct orange_srv_ws_frame * self = calloc(1, sizeof(struct orange_srv_ws_frame));
	if (self == NULL) {
		ERROR("_orange_srv_ws_frame_new: Failed to allocate new websocket frame!\n");
		return -1;
	}

	char * json = blob_field_to_json(message);
	if (json == NULL) {
		ERROR("_orange_srv_ws_frame_new: Failed to convert binary blob to JSON!\n");
		return -1;
	}

	self->len = strlen(json);
	self->buf = calloc(1, LWS_SEND_BUFFER_PRE_PADDING + self->len + LWS_SEND_BUFFER_POST_PADDING);

	if (self->buf == NULL) {
		ERROR("_orange_srv_ws_frame_new: Failed to allocate buffer for response frame!\n");
		return -1;
	}

	memcpy(self->buf + LWS_SEND_BUFFER_PRE_PADDING, json, self->len);
	if (json != NULL) {
		free(json);
	}

	*out = self;

	return 0;
}

static int _orange_srv_ws_frame_delete(struct orange_srv_ws_frame ** self) {
	if (self == NULL) {
		ERROR("_orange_srv_ws_frame_delete: Param is null!\n");
		return -1;
	}

	if (*self == NULL) {
		ERROR("_orange_srv_ws_frame_delete: Websocket frame is null!\n");
		return -1;
	}

	if ((*self)->buf != NULL) {
		free((*self)->buf);
	}

	if (*self != NULL) {
		free(*self);
	}

	*self = NULL;

	return 0;
}

static int _orange_srv_ws_client_new(struct orange_srv_ws_client ** out) {
	if (out == NULL) {
		ERROR("_orange_srv_ws_client_new: Param is null!\n");
		return -1;
	}

	struct orange_srv_ws_client * self = calloc(1, sizeof(struct orange_srv_ws_client));

	if (self == NULL) {
		ERROR("_orange_srv_ws_client_new: Failed to allocate new websocket client!\n");
		return -1;
	}

	INIT_LIST_HEAD(&self->rx_queue);
	self->rx_queue_size = 0;

	INIT_LIST_HEAD(&self->tx_queue);
	self->tx_queue_size = 0;

	self->msg = NULL;
	
	pthread_mutex_init(&self->lock, NULL);

	if (orange_message_new(&self->msg) != 0) {
		ERROR("_orange_srv_ws_client_new: Failed to create new empty message for websocket client!\n");
		return -1;
	}

	*out = self;

	return 0;
}

static int orange_srv_ws_client_delete(struct orange_srv_ws_client ** self){
	struct orange_srv_ws_frame * outgoing_frame = NULL;
	struct orange_srv_ws_frame * tmp_frame = NULL;

	if (self == NULL || *self == NULL) {
		ERROR("orange_srv_ws_client_delete: Cannot free client and client tx_queue because self is NULL!\n");
		return -1;
	}
	
	struct orange_srv_ws_client * client = *self;

	list_for_each_entry_safe(outgoing_frame, tmp_frame, &client->tx_queue, list) {
		if (outgoing_frame != NULL) {
			_orange_srv_ws_frame_delete(&outgoing_frame);
		} else {
			ERROR("orange_srv_ws_client_delete: Outgoing frame in client's tx queue is null! FIX THIS!\n");
		}
	}
	list_del_init(&client->tx_queue);
	
	struct orange_message * incoming_message = NULL;
	struct orange_message * tmp_message = NULL;
	
	list_for_each_entry_safe(incoming_message, tmp_message, &client->rx_queue, list) {
		if (incoming_message != NULL) {
			if (orange_message_delete(&incoming_message) != 0) {
				ERROR("orange_srv_ws_client_delete: Failed to free incoming message from client's rx queue!\n");
			}
		} else {
			ERROR("orange_srv_ws_client_delete: Incoming message in client's rx queue is null! FIX THIS!\n");
		}
	}
	list_del_init(&client->rx_queue);

	orange_message_delete(&client->msg); 
	
	pthread_mutex_destroy(&client->lock);

	if (*self != NULL) {
		free(*self);
	}

	*self = NULL;

	return 0;
}

static int _orange_socket_callback(struct lws * wsi, const enum lws_callback_reasons reason, void * _user, void * in, const size_t length) {
	const struct lws_protocols * proto = lws_get_protocol(wsi);

	struct orange_srv_ws_client ** user = (struct orange_srv_ws_client **)(_user);

	const int32_t peer_id = lws_get_socket_fd(wsi);
	switch (reason) {
		case LWS_CALLBACK_ESTABLISHED: {
			struct orange_srv_ws *self = (struct orange_srv_ws*)proto->user; 
			pthread_mutex_lock(&self->qlock); 
			struct orange_srv_ws_client * client = NULL;

			if (_orange_srv_ws_client_new(&client) != 0) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_ESTABLISHED): Failed to create new websocket client!\n");
				break;
			}

			orange_id_alloc(&self->clients, &client->id, 0); 
			*user = client; 
			char hostname[255], ipaddr[255]; 
			lws_get_peer_addresses(wsi, peer_id, hostname, sizeof(hostname), ipaddr, sizeof(ipaddr)); 
			DEBUG("_orange_socket_callback (LWS_CALLBACK_ESTABLISHED): Connection established! %s %s %d %08x\n", hostname, ipaddr, peer_id, client->id.id);
			//if(self->on_message) self->on_message(&self->api, (*user)->id.id, UBUS_MSG_PEER_CONNECTED, 0, NULL); 
			client->wsi = wsi; 
			pthread_mutex_unlock(&self->qlock); 
			lws_callback_on_writable(wsi); 	
			break; 
		}
		case LWS_CALLBACK_CLIENT_CONNECTION_ERROR:
			LOG("_orange_socket_callback (LWS_CALLBACK_CLIENT_CONNECTION_ERROR): Client error\n");
			break; 
		case LWS_CALLBACK_CLOSED: {
			if (_user == NULL || *user == NULL) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_CLOSED): Can't disconnect null client!\n");
				return 1;
			}

			DEBUG("_orange_socket_callback (LWS_CALLBACK_CLOSED): Client disconnected %p %p\n", _user, *user);
			struct orange_srv_ws * self = (struct orange_srv_ws *)proto->user;

			if (self == NULL) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_CLOSED): Self is null!\n");
				break;
			}

			pthread_mutex_lock(&self->qlock); 
			//if(self->on_message) self->on_message(&self->api, (*user)->id.id, UBUS_MSG_PEER_DISCONNECTED, 0, NULL); 
			orange_id_free(&self->clients, &(*user)->id); 
			orange_srv_ws_client_delete(user); 	
			pthread_mutex_unlock(&self->qlock); 
			*user = 0; 
			break; 
		}
		case LWS_CALLBACK_SERVER_WRITEABLE: {
			struct orange_srv_ws *self = (struct orange_srv_ws*)proto->user; 
			pthread_mutex_lock(&self->qlock);

			if (user == NULL || *user == NULL) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_SERVER_WRITEABLE): User is null!\n");
				pthread_mutex_unlock(&self->qlock);
				break;
			}

			if ((*user)->disconnect) {
				pthread_mutex_unlock(&self->qlock);
				lws_close_reason(wsi, LWS_CLOSE_STATUS_GOINGAWAY, NULL, 0);
				return -1;
			}

			while (!list_empty(&(*user)->tx_queue)) {
				// TODO: handle partial writes correctly 
				struct orange_srv_ws_frame * frame = list_first_entry(&(*user)->tx_queue, struct orange_srv_ws_frame, list);
				do {
					int left = frame->len - frame->sent_count; 
					int towrite = left; 
					int flags; 
					if(frame->sent_count == 0){
						flags = LWS_WRITE_TEXT; 
					} else {
						flags = LWS_WRITE_CONTINUATION; 
					}

					// fragment the message by standard mtu size. 
					if(left > 1500){
						towrite = 1500;
						flags |= LWS_WRITE_NO_FIN; 
					} 

					int n = lws_write(wsi, &frame->buf[LWS_SEND_BUFFER_PRE_PADDING]+frame->sent_count, towrite, flags);
					if(n < 0) { 
						DEBUG("_orange_socket_callback (LWS_CALLBACK_SERVER_WRITEABLE): Error while sending data over websocket!\n");
						pthread_mutex_unlock(&self->qlock); 
						// disconnect
						return 1; 
					}
					// increment sent count
					frame->sent_count += n; 

					DEBUG("_orange_socket_callback (LWS_CALLBACK_SERVER_WRITEABLE): Sent %d out of %d bytes\n", frame->sent_count, frame->len);

				} while(frame->sent_count < frame->len && !lws_partial_buffered(wsi));  
	
				// FIXME: is this always going to be called at the right time? 
				if(frame->sent_count >= frame->len){
					list_del_init(&frame->list); 
					_orange_srv_ws_frame_delete(&frame);
					(*user)->tx_queue_size--;
				} 

				// if there is more then we need to tell lws to call us again
				if(lws_partial_buffered(wsi)){
					lws_callback_on_writable(wsi); 
					break; 
				} 
			}
			pthread_mutex_unlock(&self->qlock); 
			// FIXME: we need to only call this when we actually either have more data to write. But we do this every time for now just to make sure server works. 
			//lws_callback_on_writable(wsi); 	
			//lws_rx_flow_control(wsi, 1); 
			break; 
		}
		case LWS_CALLBACK_RECEIVE: {
			if (proto == NULL) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): lws protocols is null!\n");
				return 1;
			}

			if (user == NULL || *user == NULL) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Websocket client is null!\n");
				return 1;
			}

			struct orange_srv_ws * self = (struct orange_srv_ws *)(proto->user);

			if (self == NULL) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Self is null!\n");
				return 1;
			}

			struct orange_srv_ws_client * client = *user;

			pthread_mutex_lock(&client->lock);
			if (client->disconnect) {
				lws_close_reason(wsi, LWS_CLOSE_STATUS_GOINGAWAY, NULL, 0);
				pthread_mutex_unlock(&client->lock);
				return -1;
			}

			if (client->rx_queue_size >= RX_QUEUE_SIZE_LIMIT) {
				LOG("_orange_socket_callback: Client RX queue hit size limit! Disconnecting client!\n");
				lws_close_reason(wsi, LWS_CLOSE_STATUS_GOINGAWAY, NULL, 0);
				pthread_mutex_unlock(&client->lock);
				return -1;
			}

			pthread_mutex_unlock(&client->lock);

			pthread_mutex_lock(&self->rx_window_lock);

			const uint64_t current_timestamp = (uint64_t)(time(NULL));

			if (current_timestamp - self->rx_window_tracker_last_reset >= (uint64_t)(RX_WINDOW_RESET_INTERVAL)) {
				self->rx_window_tracker = 0;
				self->rx_window_tracker_last_reset = current_timestamp;
				self->logged_overload = false;
			}

			if ((self->rx_window_tracker += 1) >= MAX_RX_WINDOW) {
				if (!self->logged_overload) {
					LOG("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Websocket server overloaded! Received %llu requests in %llu second window exceeds limit!\n", self->rx_window_tracker, current_timestamp - self->rx_window_tracker_last_reset);
					self->logged_overload = true;
				}

				pthread_mutex_unlock(&self->rx_window_lock);

				usleep(5000);

				break;
			}

			TRACE("_orange_socket_callback (LWS_CALLBACK_RECEIVE): RX window size is %llu. Last reset %llu seconds ago.\n", self->rx_window_tracker, current_timestamp - self->rx_window_tracker_last_reset);

			pthread_mutex_unlock(&self->rx_window_lock);

			if(client->buffer_start + length > sizeof(client->buffer)){
				// messages larger than maximum size are discarded
				client->buffer_start = 0;
				ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Message too large! Discarded!\n");
				break; 
			}
			TRACE("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Received fragment of %i bytes\n", (int)length);
			if(lws_is_final_fragment(wsi)) {
				// write final fragment
				char * client_buffer_ptr = client->buffer + client->buffer_start;
				memcpy(client_buffer_ptr, in, length);
				client_buffer_ptr[length] = 0;

				blob_reset(&client->msg->buf);

				if (!JSON_check_string(self->jc, client->buffer) || !blob_put_json(&client->msg->buf, client->buffer)) {
					LOG("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Received invalid JSON from client!\n");

					struct orange_jsonrpc_response * error_response = NULL;

					if (orange_jsonrpc_response_new(&error_response) != 0) {
						ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Failed to create new JSON-RPC response for JSON parse error response!\n");
						break;
					}

					if (orange_jsonrpc_response_initialize(error_response, (*user)->id.id) != 0) {
						ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Failed to initialize new JSON-RPC response for JSON parse error response!\n");
						break;
					}

					error_response->status = JSONRPC_RESPONSE_STATUS_ENUMERATION_SKIPPED;

					orange_blob_add_jsonrpc_error(&error_response->message->buf, JSONRPC_ERROR_PARSE_ERROR);

					if (orange_jsonrpc_response_complete(error_response) != 0) {
						ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Failed to complete new JSON-RPC response for JSON parse error response!\n");
						break;
					}

					orange_server_send(&self->api, &error_response->message);

					if (orange_jsonrpc_response_delete(&error_response) != 0) {
						ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Failed to delete parse error response!\n");
					}

					break;
				}

				// place the message on the queue
				client->msg->peer = client->id.id; 
				pthread_mutex_lock(&client->lock); 

				list_add_tail(&client->msg->list, &client->rx_queue);
				client->rx_queue_size++;

				client->msg = NULL;

				if (orange_message_new(&client->msg) != 0) {
					ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Failed to create new incoming message for websocket client!\n");
					return 1;
				}

				blob_reset(&client->msg->buf); 
				client->buffer_start = 0;

				pthread_mutex_lock(&self->qlock);
				pthread_cond_signal(&self->rx_ready);
				pthread_mutex_unlock(&self->qlock);

				pthread_mutex_unlock(&client->lock); 
			} else {
				char * client_buffer_ptr = client->buffer + client->buffer_start; 
				memcpy(client_buffer_ptr, in, length); 
				client_buffer_ptr[length] = 0; 
				client->buffer_start += length; 
			}
			
			break; 
		}
		/*case LWS_CALLBACK_HTTP: {
			struct orange_srv_ws *self = (struct orange_srv_ws*)proto->user; 
            char *requested_uri = (char *) in;
            DEBUG("requested URI: %s\n", requested_uri);
           
            if (strcmp(requested_uri, "/") == 0) 
				requested_uri = "/index.html"; 

			// allocate enough memory for the resource path
			char *resource_path = malloc(strlen(self->www_root) + strlen(requested_uri) + 1);
		   
			// join current working direcotry to the resource path
			sprintf(resource_path, "%s%s", self->www_root, requested_uri);
			DEBUG("resource path: %s\n", resource_path);
		   
			char *extension = strrchr(resource_path, '.');
		  	const char *mime = mimetype_lookup(extension); 
		   
			// by default non existing resources return code 404
			lws_serve_http_file(wsi, resource_path, mime, NULL, 0);
			// we have to check this otherwise we will get incomplete transfers
			if(lws_send_pipe_choked(wsi)) break; 
			// return 1 so that the connection shall be closed
			return 1; 
       	} break;  */   
		default: { 
			
		} break; 
	};

	return 0; 
}

static void _websocket_destroy(orange_server_t socket){
	struct orange_srv_ws *self = container_of(socket, struct orange_srv_ws, api); 

	pthread_mutex_lock(&self->lock); 
	self->shutdown = true; 
	lws_cancel_service(self->ctx); 
	pthread_mutex_unlock(&self->lock); 

	LOG("_websocket_destroy: Joining worker thread..\n");
	pthread_join(self->thread, NULL);

	// For some reason, this causes a segfault. Not quite sure why.
	//if(self->ctx) lws_context_destroy(self->ctx);

	pthread_mutex_destroy(&self->qlock); 
	pthread_mutex_destroy(&self->lock);
	pthread_mutex_destroy(&self->rx_window_lock);
	pthread_cond_destroy(&self->rx_ready);

	struct orange_id *id, *tmp; 
	avl_for_each_element_safe(&self->clients, id, avl, tmp){
		struct orange_srv_ws_client *client = container_of(id, struct orange_srv_ws_client, id);  
		orange_id_free(&self->clients, &client->id); 
		orange_srv_ws_client_delete(&client); 
	}

	JSON_check_free(&self->jc); 

	free(self->protocols);
	free(self);

	LOG("_websocket_destroy: Websocket server successfully cleaned up.\n");
}

#include <arpa/inet.h>
#include <net/if.h>
#include <ifaddrs.h>

static int _find_interface_from_ip(const char *ip, char *ifname, size_t out_size){
	struct ifaddrs *addrs, *iap;
	struct sockaddr_in *sa;
	getifaddrs(&addrs);
	for (iap = addrs; iap != NULL; iap = iap->ifa_next) {
		if(!iap->ifa_addr) continue; // some interfaces can have this set to null! 
		int family = iap->ifa_addr->sa_family; 
		if ((iap->ifa_flags & IFF_UP) && (family == AF_INET || family == AF_INET6)) {
			char host[NI_MAXHOST+1]; 	
			int s = getnameinfo(iap->ifa_addr,
				   (family == AF_INET) ? sizeof(struct sockaddr_in) :
										 sizeof(struct sockaddr_in6),
				   host, NI_MAXHOST,
				   NULL, 0, NI_NUMERICHOST);
			if (s != 0) {
			   printf("getnameinfo() failed: %s\n", gai_strerror(s));
			} else if(strcmp(ip, host) == 0){
				strncpy(ifname, iap->ifa_name, out_size); 
				freeifaddrs(addrs); 
				return 0; 
			}
		}
	}
	freeifaddrs(addrs);
	return -ENOENT; 
}

static int _websocket_listen(orange_server_t socket, const char *path){
	struct orange_srv_ws *self = container_of(socket, struct orange_srv_ws, api); 
	struct lws_context_creation_info info; 
	memset(&info, 0, sizeof(info)); 

	char proto[NAME_MAX], ip[NAME_MAX], file[NAME_MAX], ifname[16]; 
	int port = 5303; 
	if(!url_scanf(path, proto, ip, &port, file)){
		fprintf(stderr, "Could not parse url: %s\n", path); 
		return -1; 
	}

	if(strlen(ip) && _find_interface_from_ip(ip, ifname, sizeof(ifname)) < 0){
		fprintf(stderr, "Could not find interface on which to listen for '%s' when creating websocket!\n", ip); 
		return -1; 
	}

	if(strlen(ifname)){
		info.iface = ifname; 
		INFO("WARNING: no interface name supplied so will be listening on ALL interfaces. If this is not what you want then supply an ip address on which to listen!\n"); 
	}	
	
	DEBUG("starting server on '%s:%d'\n", (strlen(ifname))?ifname:"*", port); 

	info.port = port;
	info.gid = -1; 
	info.uid = -1; 
	info.user = self; 
	info.protocols = self->protocols; 
	//info.extensions = lws_get_internal_extensions();
	info.options = LWS_SERVER_OPTION_VALIDATE_UTF8;

	pthread_mutex_lock(&self->lock); 
	self->ctx = lws_create_context(&info); 
	pthread_mutex_unlock(&self->lock);

	return 0; 
}

static int _websocket_connect(orange_server_t socket, const char *path){
	//struct orange_srv_ws *self = container_of(socket, struct orange_srv_ws, api); 
	return -1; 
}

static void *_websocket_server_thread(void *ptr){
	struct orange_srv_ws *self = (struct orange_srv_ws*)ptr; 
	prctl(PR_SET_NAME, "ws_server"); 
	pthread_mutex_lock(&self->lock); 
	while(!self->shutdown){
		if(self->ctx){
			struct orange_id *id; 
			// go over all clients and fire writable callback if there is data pending
			pthread_mutex_lock(&self->qlock); 
			avl_for_each_element(&self->clients, id, avl){
				struct orange_srv_ws_client *client = (struct orange_srv_ws_client*)container_of(id, struct orange_srv_ws_client, id);  
				if(!list_empty(&client->tx_queue)){
					lws_callback_on_writable(client->wsi); 
				}
			}
			pthread_mutex_unlock(&self->qlock); 

			pthread_mutex_unlock(&self->lock); 
			lws_service(self->ctx, 5000);
			pthread_mutex_lock(&self->lock); 
		} else {
			pthread_mutex_unlock(&self->lock); 
			usleep(1000);
			pthread_mutex_lock(&self->lock); 
		}
	}
	pthread_mutex_unlock(&self->lock); 
	pthread_exit(0); 
	return 0; 
}

static int _websocket_send(orange_server_t socket, struct orange_message ** msg){
	struct orange_srv_ws * self = container_of(socket, struct orange_srv_ws, api);

	if (self->ctx == NULL) {
		ERROR("_websocket_send: lws context is null!\n");
		return -1;
	}

	if ((*msg)->peer == 0) {
		// this is a broadcast message
		struct orange_id *id, *tmp;

		pthread_mutex_lock(&self->lock); 
		pthread_mutex_lock(&self->qlock);

		avl_for_each_element_safe(&self->clients, id, avl, tmp) {
			struct orange_srv_ws_client * client = container_of(id, struct orange_srv_ws_client, id);

			if (client == NULL) {
				continue;
			}

			if (client->tx_queue_size > 50) {
				ERROR("_websocket_send: Client TX queue size reached 50 frames! Disconnecting client!!\n");

				client->disconnect = true;

				pthread_mutex_unlock(&self->qlock);
				pthread_mutex_unlock(&self->lock);

				lws_cancel_service(self->ctx);

				return -1;
			}

			struct orange_srv_ws_frame * frame = NULL;

			if (_orange_srv_ws_frame_new(blob_field_first_child(blob_head(&(*msg)->buf)), &frame) != 0) {
				ERROR("_websocket_send: Failed to create new websocket frame!\n");

				pthread_mutex_unlock(&self->qlock);
				pthread_mutex_unlock(&self->lock);

				return -1;
			}

			list_add_tail(&frame->list, &client->tx_queue);
			client->tx_queue_size++;
		}

		pthread_mutex_unlock(&self->qlock); 
		pthread_mutex_unlock(&self->lock); 
	} else {
		pthread_mutex_lock(&self->qlock);

		struct orange_id *id = orange_id_find(&self->clients, (*msg)->peer); 
		if (id == NULL) {
			pthread_mutex_unlock(&self->qlock);

			return -1; 
		}
		
		struct orange_srv_ws_client * client = (struct orange_srv_ws_client *)container_of(id, struct orange_srv_ws_client, id);

		if (client == NULL) {
			pthread_mutex_unlock(&self->qlock);

			return -1;
		}

		if (client->tx_queue_size > 50) {
			ERROR("_websocket_send: Client TX queue size reached 50 frames! Disconnecting client!!\n");

			client->disconnect = true;

			if (client->wsi != NULL) {
				lws_callback_on_writable(client->wsi);
			}

			pthread_mutex_unlock(&self->qlock);

			lws_cancel_service(self->ctx);

			return -1;
		}

		struct orange_srv_ws_frame * frame = NULL;

		if (_orange_srv_ws_frame_new(blob_field_first_child(blob_head(&(*msg)->buf)), &frame) != 0) {
			ERROR("_websocket_send: Failed to create new websocket frame!\n");

			pthread_mutex_unlock(&self->qlock);

			return -1;
		}

		list_add_tail(&frame->list, &client->tx_queue);
		client->tx_queue_size++;

		pthread_mutex_unlock(&self->qlock); 
	}

	lws_cancel_service(self->ctx);

	return 0; 
}

static void *_websocket_userdata(orange_server_t socket, void *ptr){
	struct orange_srv_ws *self = container_of(socket, struct orange_srv_ws, api); 
	pthread_mutex_lock(&self->lock); 
	if(!ptr) {
		void *ret = self->user_data; 
		pthread_mutex_unlock(&self->lock); 
		return ret; 
	}
	self->user_data = ptr; 
	pthread_mutex_unlock(&self->lock); 
	return ptr; 
}

static int64_t _websocket_recv(orange_server_t socket, struct orange_message ** incoming_message_list, const size_t max_incoming_messages, const uint64_t timeout_us) {
	struct orange_srv_ws * self = container_of(socket, struct orange_srv_ws, api);

	pthread_mutex_lock(&self->lock); 
	if(self->shutdown) {
		pthread_mutex_unlock(&self->lock); 
		return -1; 
	}
	pthread_mutex_unlock(&self->lock);

	struct orange_id * client_id = NULL;
	struct orange_id * tmp_client_id = NULL;

	size_t received_messages = 0;

	avl_for_each_element_safe(&self->clients, client_id, avl, tmp_client_id) {
		if (client_id == NULL) {
			ERROR("_websocket_recv: Null client id in avl tree!\n");
			continue;
		}

		struct orange_srv_ws_client * client = container_of(client_id, struct orange_srv_ws_client, id);

		if (client == NULL) {
			ERROR("_websocket_recv: Null client in avl tree!\n");
			continue;
		}

		pthread_mutex_lock(&client->lock);

		while (!list_empty(&client->rx_queue)) {
			if (received_messages >= max_incoming_messages) {
				pthread_mutex_unlock(&client->lock);
				return received_messages;
			}

			struct orange_message * incoming_message = list_first_entry(&client->rx_queue, struct orange_message, list);

			incoming_message_list[received_messages] = incoming_message;
			list_del_init(&incoming_message->list);

			received_messages++;
		}

		pthread_mutex_unlock(&client->lock);
	}

	pthread_mutex_lock(&self->qlock);

	struct timespec t;
	timespec_from_now_us(&t, timeout_us);

	if (received_messages == 0) {
		pthread_cond_timedwait(&self->rx_ready, &self->qlock, &t);

		pthread_mutex_unlock(&self->qlock);

		return -EAGAIN;
	}

	pthread_mutex_unlock(&self->qlock);

	return received_messages;
}

orange_server_t orange_ws_server_new(const char *www_root){
	struct orange_srv_ws *self = calloc(1, sizeof(struct orange_srv_ws)); 
	assert(self); 
	self->www_root = (www_root)?www_root:"/www/"; 
	self->protocols = calloc(2, sizeof(struct lws_protocols)); 
	assert(self->protocols); 
	self->protocols[0] = (struct lws_protocols){
		.name = "rpc",
		.callback = _orange_socket_callback,
		.per_session_data_size = sizeof(struct orange_srv_ws_client*),
		.user = self
	};
	self->rx_window_tracker = 0;
	self->rx_window_tracker_last_reset = 0;
	self->logged_overload = false;
	orange_id_tree_init(&self->clients); 
	pthread_mutex_init(&self->lock, NULL); 
	pthread_mutex_init(&self->qlock, NULL);
	pthread_mutex_init(&self->rx_window_lock, NULL);
	pthread_cond_init(&self->rx_ready, NULL);
	static const struct orange_server_api api = {
		.destroy = _websocket_destroy, 
		.listen = _websocket_listen, 
		.connect = _websocket_connect, 
		.send = _websocket_send, 
		.recv = _websocket_recv, 
		.userdata = _websocket_userdata
	}; 
	self->api = &api; 
	self->jc = JSON_check_new(10); 
	pthread_create(&self->thread, NULL, _websocket_server_thread, self); 
	return &self->api; 
}
