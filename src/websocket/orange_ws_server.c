/** :ms-top-comment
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
*
* REWRITTEN BY: Riley J. Theriault (she/her)
* EMAIL: rileyjtheriault@gmail.com
*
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

#include "../rpc/orange.h"
#include "../rpc/orange_id.h"
#include "../utils/internal.h"
#include "../utils/util.h"

#include "../blobpack/blobpack.h"

#include "../rpc/json_rpc.h"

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

static int _orange_srv_ws_client_new(struct orange_srv_ws_client * self) {
	if (self == NULL) {
		ERROR("_orange_srv_ws_client_new: Param is null!\n");
		return -1;
	}

	INIT_LIST_HEAD(&self->rx_queue);
	self->rx_queue_size = 0;

	INIT_LIST_HEAD(&self->tx_queue);
	self->tx_queue_size = 0;

	self->rx_buffer = calloc(CLIENT_RX_BUFFER_SIZE + CLIENT_RX_BUFFER_TAIL_PADDING, sizeof(char));
	if (self->rx_buffer == NULL) {
		ERROR("_orange_srv_ws_client_new: Failed to allocate client RX buffer!\n");
		return -1;
	}
	self->rx_buffer_start = 0;

	self->rx_window_tracker = 0;
	self->rx_window_tracker_last_reset = 0;

	self->disconnect = false;
	
	pthread_mutex_init(&self->lock, NULL);

	return 0;
}

static int orange_srv_ws_client_delete(struct orange_srv_ws_client * client){
	struct orange_srv_ws_frame * outgoing_frame = NULL;
	struct orange_srv_ws_frame * tmp_frame = NULL;

	pthread_mutex_lock(&client->lock);

	list_for_each_entry_safe(outgoing_frame, tmp_frame, &client->tx_queue, list) {
		if (outgoing_frame == NULL || _orange_srv_ws_frame_delete(&outgoing_frame) != 0) {
			ERROR("orange_srv_ws_client_delete: Failed to delete frame in client tx queue!\n");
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
			ERROR("orange_srv_ws_client_delete: Incoming message in client's rx queue is null!\n");
		}
	}
	list_del_init(&client->rx_queue);

	if (client->rx_buffer != NULL) {
		free(client->rx_buffer);
		client->rx_buffer = NULL;
	}

	pthread_mutex_unlock(&client->lock);
	
	pthread_mutex_destroy(&client->lock);

	return 0;
}

static uint64_t _generate_peer_id() {
	uint8_t buffer[8];
	FILE * urandom = fopen("/dev/urandom", "r");

	if (urandom == NULL) {
		ERROR("_generate_server_challenge: Failed to open /dev/urandom to create peer id.\n");
		return -1;
	}

	if (fread(buffer, 1, sizeof(buffer), urandom) != sizeof(buffer)) {
		ERROR("_generate_server_challenge: Failed to read from /dev/urandom to create peer id.\n");
		fclose(urandom);
		return -1;
	}

	uint64_t peer_id = 0;
	memcpy(&peer_id, buffer, sizeof(peer_id));

	fclose(urandom);

	return peer_id;
}

static int _orange_socket_callback(struct lws * wsi, const enum lws_callback_reasons reason, void * _user, void * in, const size_t length) {
	const struct lws_protocols * proto = lws_get_protocol(wsi);

	struct orange_srv_ws_client ** user = (struct orange_srv_ws_client **)(_user);

	switch (reason) {
		case LWS_CALLBACK_ESTABLISHED: {
			const uint64_t peer_id = _generate_peer_id();
			const int32_t socket_fd = lws_get_socket_fd(wsi);

			struct orange_srv_ws *self = (struct orange_srv_ws*)proto->user; 
			pthread_mutex_lock(&self->qlock);

			if (orange_hashmap_emplace(self->clients, &peer_id, NULL) != 0) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_ESTABLISHED): Failed to add client to map!\n");
			}

			size_t client_idx = 0;

			if (orange_hashmap_find(self->clients, &peer_id, &client_idx) != 0) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_ESTABLISHED): Failed to add client to map!\n");
			}

			struct orange_srv_ws_client * client = ORANGE_HASHMAP_GET_INDEX_VALUE(self->clients, client_idx, struct orange_srv_ws_client);

			if (_orange_srv_ws_client_new(client) != 0) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_ESTABLISHED): Failed to create new websocket client!\n");
				break;
			}

			char hostname[255], ipaddr[255];
			lws_get_peer_addresses(wsi, socket_fd, hostname, sizeof(hostname), ipaddr, sizeof(ipaddr));
			DEBUG("_orange_socket_callback (LWS_CALLBACK_ESTABLISHED): Connection established! %s %s %llu\n", hostname, ipaddr, peer_id);
			//if(self->on_message) self->on_message(&self->api, (*user)->id.id, UBUS_MSG_PEER_CONNECTED, 0, NULL);
			client->wsi = wsi;
			client->peer_id = peer_id;

			*user = client;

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
				break;
			}

			struct orange_srv_ws * self = (struct orange_srv_ws *)proto->user;

			if (self == NULL) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_CLOSED): Self is null!\n");
				break;
			}

			pthread_mutex_lock(&(*user)->lock);
			(*user)->disconnect = true;
			pthread_mutex_unlock(&(*user)->lock);

			pthread_mutex_lock(&self->qlock);
			//if(self->on_message) self->on_message(&self->api, (*user)->id.id, UBUS_MSG_PEER_DISCONNECTED, 0, NULL);
			//orange_id_free(&self->clients, &(*user)->id);

			struct orange_srv_ws_client * client = *user;

			const uint64_t peer_id = (*user)->peer_id;
			DEBUG("_orange_socket_callback (LWS_CALLBACK_CLOSED): Client disconnected %p %p %llu\n", _user, client, peer_id);

			size_t client_idx = 0;

			if (orange_srv_ws_client_delete(client) != 0) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_CLOSED): Failed to delete websocket client!\n");
			}

			if (orange_hashmap_remove(self->clients, &peer_id) != 0) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_CLOSED): Failed to remove client from map!\n");
			}

			pthread_mutex_unlock(&self->qlock); 
			*user = 0; 
			break; 
		}
		case LWS_CALLBACK_SERVER_WRITEABLE: {
			struct orange_srv_ws *self = (struct orange_srv_ws*)proto->user;

			if (user == NULL || *user == NULL || self == NULL) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_SERVER_WRITEABLE): User is null!\n");
				pthread_mutex_unlock(&self->qlock);
				break;
			}

			struct orange_srv_ws_client * client = *user;

			pthread_mutex_lock(&client->lock);

			if ((*user)->disconnect) {
				pthread_mutex_unlock(&client->lock);
				lws_close_reason(wsi, LWS_CLOSE_STATUS_GOINGAWAY, NULL, 0);
				return -1;
			}


			while (!list_empty(&client->tx_queue)) {
				// TODO: handle partial writes correctly 
				struct orange_srv_ws_frame * frame = list_first_entry(&client->tx_queue, struct orange_srv_ws_frame, list);
				list_del_init(&frame->list);

				do {
					const int left = frame->len - frame->sent_count;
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

					const int n = lws_write(wsi, &frame->buf[LWS_SEND_BUFFER_PRE_PADDING]+frame->sent_count, towrite, flags);
					if(n < 0) { 
						DEBUG("_orange_socket_callback (LWS_CALLBACK_SERVER_WRITEABLE): Error while sending data over websocket!\n");
						pthread_mutex_unlock(&client->lock);
						// disconnect
						return 1; 
					}
					// increment sent count
					frame->sent_count += n; 

					DEBUG("_orange_socket_callback (LWS_CALLBACK_SERVER_WRITEABLE): Sent %d out of %d bytes\n", frame->sent_count, frame->len);

				} while(frame->sent_count < frame->len && !lws_partial_buffered(wsi));  
	
				// FIXME: is this always going to be called at the right time? 
				if (frame->sent_count >= frame->len) {
					_orange_srv_ws_frame_delete(&frame);
					client->tx_queue_size--;
				} 

				// if there is more then we need to tell lws to call us again
				if (lws_partial_buffered(wsi)) {
					lws_callback_on_writable(wsi);
					break;
				} 
			}
			pthread_mutex_unlock(&client->lock);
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
				lws_callback_on_writable(wsi);
				pthread_mutex_unlock(&client->lock);
				return 1;
			}

			if (client->rx_queue_size >= RX_QUEUE_SIZE_LIMIT) {
				LOG("_orange_socket_callback: Client RX queue hit size limit! Disconnecting client!\n");
				client->disconnect = true;
				lws_callback_on_writable(wsi);
				pthread_mutex_unlock(&client->lock);
				return 1;
			}
			pthread_mutex_unlock(&client->lock);

			pthread_mutex_lock(&self->rx_window_lock);

			const uint64_t current_timestamp = (uint64_t)(time(NULL));

			if (current_timestamp - self->rx_window_tracker_last_reset >= (uint64_t)(RX_WINDOW_RESET_INTERVAL)) {
				self->rx_window_tracker = 0;
				self->rx_window_tracker_last_reset = current_timestamp;
				self->logged_overload = false;
			}

			if (current_timestamp - client->rx_window_tracker_last_reset >= (uint64_t)(RX_WINDOW_RESET_INTERVAL)) {
				client->rx_window_tracker = 0;
				client->rx_window_tracker_last_reset = current_timestamp;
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

			if ((client->rx_window_tracker += 1) >= MAX_CLIENT_RX_WINDOW) {
				LOG("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Websocket server overloaded! Received %llu requests from single client in %llu second window exceeds limit! Disconnecting client!\n", client->rx_window_tracker, current_timestamp - client->rx_window_tracker_last_reset);

				pthread_mutex_unlock(&self->rx_window_lock);

				pthread_mutex_lock(&client->lock);
				client->disconnect = true;
				pthread_mutex_unlock(&client->lock);

				lws_callback_on_writable(wsi);

				return 1;
			}

			pthread_mutex_unlock(&self->rx_window_lock);

			pthread_mutex_lock(&client->lock);

			if (client->rx_buffer_start + length >= CLIENT_RX_BUFFER_SIZE) {
				// messages larger than maximum size are discarded
				ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Message too large! Discarded!\n");

				client->rx_buffer_start = 0;

				pthread_mutex_unlock(&client->lock);

				break; 
			}

			if (!lws_is_final_fragment(wsi)) {
				TRACE("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Received fragment of %zu bytes\n", length);

				char * client_buffer_ptr = client->rx_buffer + client->rx_buffer_start;

				memcpy(client_buffer_ptr, in, length);
				client_buffer_ptr[length] = '\0';

				client->rx_buffer_start += length;

				pthread_mutex_unlock(&client->lock);

				break;
			}

			TRACE("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Received message of %zu bytes\n", length);

			char * client_buffer_ptr = client->rx_buffer + client->rx_buffer_start;

			memcpy(client_buffer_ptr, in, length);
			client_buffer_ptr[length] = '\0';

			client->rx_buffer_start = 0;

			if (!JSON_check_string(self->jc, client->rx_buffer)) {
				LOG("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Received invalid JSON from client! JSON check failed!\n");

				pthread_mutex_unlock(&client->lock);

				struct orange_jsonrpc_response * error_response = NULL;

				if (orange_jsonrpc_response_new(&error_response) != 0) {
					ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Failed to create new JSON-RPC response for JSON parse error response!\n");
					break;
				}

				if (orange_jsonrpc_response_initialize(error_response, client->peer_id) != 0) {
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

			struct orange_message * incoming_message = NULL;

			if (orange_message_new(&incoming_message) != 0) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Failed to create new incoming message for client!\n");

				pthread_mutex_unlock(&client->lock);

				return 1;
			}

			if (!blob_put_json(&incoming_message->buf, client->rx_buffer)) {
				LOG("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Failed to parse JSON into binary blob!\n");

				if (orange_message_delete(&incoming_message) != 0) {
					ERROR("_orange_socket_callback: (LWS_CALLBACK_RECEIVE): Failed to delete incoming message!\n");
				}

				pthread_mutex_unlock(&client->lock);

				struct orange_jsonrpc_response * error_response = NULL;

				if (orange_jsonrpc_response_new(&error_response) != 0) {
					ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Failed to create new JSON-RPC response for JSON parse error response!\n");
					break;
				}

				if (orange_jsonrpc_response_initialize(error_response, client->peer_id) != 0) {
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

			incoming_message->peer = client->peer_id;

			list_add_tail(&incoming_message->list, &client->rx_queue);
			client->rx_queue_size++;

			pthread_mutex_unlock(&client->lock);

			pthread_mutex_lock(&self->qlock);
			pthread_cond_signal(&self->rx_signal);
			pthread_mutex_unlock(&self->qlock);
			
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
	pthread_cond_destroy(&self->rx_signal);

	//struct orange_id *id, *tmp;
	//avl_for_each_element_safe(&self->clients, id, avl, tmp){
	//	struct orange_srv_ws_client *client = container_of(id, struct orange_srv_ws_client, id);
	//	orange_id_free(&self->clients, &client->id);
	//	orange_srv_ws_client_delete(&client);
	//
	//
	//}

	if (orange_hashmap_delete(&self->clients) != 0) {
		ERROR("_websocket_destroy: Failed to delete client map!\n");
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
	while (!self->shutdown) {
		if (self->ctx) {
			pthread_mutex_unlock(&self->lock);
			lws_service(self->ctx, 50);
			pthread_mutex_lock(&self->lock);

			pthread_mutex_lock(&self->qlock);

			if (self->clients->size != 0) {
				ORANGE_HASHMAP_FOR_EACH_NOT_EMPTY(self->clients) {
					const struct orange_srv_ws_client * client = ORANGE_HASHMAP_GET_INDEX_VALUE(self->clients, i, struct orange_srv_ws_client);

					if (client == NULL) {
						ERROR("_websocket_server_thread: Client is null!\n");
						continue;
					}

					if (!list_empty(&client->tx_queue)) {
						lws_callback_on_writable(client->wsi);
					}
				}
			}

			pthread_mutex_unlock(&self->qlock);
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

static int _websocket_send(orange_server_t socket, struct orange_message ** msg) {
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

		//avl_for_each_element_safe(&self->clients, id, avl, tmp) {
		ORANGE_HASHMAP_FOR_EACH_NOT_EMPTY(self->clients) {
			struct orange_srv_ws_client * client = ORANGE_HASHMAP_GET_INDEX_VALUE(self->clients, i, struct orange_srv_ws_client); //container_of(id, struct orange_srv_ws_client, id);

			if (client == NULL) {
				continue;
			}

			if (client->tx_queue_size > TX_QUEUE_SIZE_LIMIT) {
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

		size_t client_idx = 0;
		if (orange_hashmap_find(self->clients, &(*msg)->peer, &client_idx) != 0) {
			ERROR("_websocket_send: Failed to find client for outgoing response!\n");

			pthread_mutex_unlock(&self->qlock);

			return -1;
		}

		struct orange_srv_ws_client * client = ORANGE_HASHMAP_GET_INDEX_VALUE(self->clients, client_idx, struct orange_srv_ws_client);

		pthread_mutex_unlock(&self->qlock);

		if (client == NULL) {
			ERROR("_websocket_send: Client is null!\n");
			return -1;
		}

		pthread_mutex_lock(&client->lock);

		if (client->disconnect) {
			ERROR("_websocket_send: Client disconnected!\n");

			pthread_mutex_unlock(&client->lock);

			if (client->wsi != NULL) {
				lws_callback_on_writable(client->wsi);
			}

			lws_cancel_service(self->ctx);

			usleep(10000);

			return -1;
		}

		if (client->tx_queue_size > 50) {
			ERROR("_websocket_send: Client TX queue size reached 50 frames! Disconnecting client!!\n");

			client->disconnect = true;

			pthread_mutex_unlock(&client->lock);

			if (client->wsi != NULL) {
				lws_callback_on_writable(client->wsi);
			}

			lws_cancel_service(self->ctx);

			return -1;
		}

		struct orange_srv_ws_frame * frame = NULL;

		if (_orange_srv_ws_frame_new(blob_field_first_child(blob_head(&(*msg)->buf)), &frame) != 0) {
			ERROR("_websocket_send: Failed to create new websocket frame!\n");

			pthread_mutex_unlock(&client->lock);

			return -1;
		}

		list_add_tail(&frame->list, &client->tx_queue);
		client->tx_queue_size++;

		pthread_mutex_unlock(&client->lock);
	}

	lws_cancel_service(self->ctx);

	pthread_mutex_lock(&self->qlock);
	pthread_cond_signal(&self->tx_signal);
	pthread_mutex_unlock(&self->qlock);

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

static int64_t _websocket_recv(orange_server_t socket, const uint64_t timeout_us, void * rpc, int (*rpc_callback)(void *, struct orange_srv_ws_client *, struct orange_message *)) {
	struct orange_srv_ws * self = container_of(socket, struct orange_srv_ws, api);

	pthread_mutex_lock(&self->lock); 
	if(self->shutdown) {
		pthread_mutex_unlock(&self->lock); 
		return -1; 
	}
	pthread_mutex_unlock(&self->lock);

	size_t received_messages = 0;

	pthread_mutex_lock(&self->qlock);

	while (true) {
		size_t clients = 0;
		size_t empty_clients = 0;

		//avl_for_each_element_safe(&self->clients, client_id, avl, tmp_client_id) {

		if (self->clients->size == 0) {
			break;
		}

		ORANGE_HASHMAP_FOR_EACH_NOT_EMPTY(self->clients) {
			if (clients >= self->clients->size) {
				break;
			}

			struct orange_srv_ws_client * client = ORANGE_HASHMAP_GET_INDEX_VALUE(self->clients, i, struct orange_srv_ws_client); //container_of(client_id, struct orange_srv_ws_client, id);

			if (client == NULL) {
				ERROR("_websocket_recv: Null client in avl tree!\n");
				continue;
			}

			clients++;

			pthread_mutex_lock(&client->lock);

			if (client->disconnect) {
				ERROR("_websocket_send: Client disconnected!\n");

				pthread_mutex_unlock(&client->lock);
				pthread_mutex_unlock(&self->qlock);

				if (client->wsi != NULL) {
					lws_callback_on_writable(client->wsi);
				}

				lws_cancel_service(self->ctx);

				return -1;
			}

			if (list_empty(&client->rx_queue)) {
				pthread_mutex_unlock(&client->lock);

				empty_clients++;

				continue;
			}

			struct orange_message * incoming_message = list_first_entry(&client->rx_queue, struct orange_message, list);

			if (incoming_message->buf.buf == NULL) {
				pthread_mutex_unlock(&client->lock);
				continue;
			}

			list_del_init(&incoming_message->list);
			client->rx_queue_size--;

			pthread_mutex_unlock(&self->qlock);
			rpc_callback(rpc, client, incoming_message);
			pthread_mutex_lock(&self->qlock);

			received_messages++;

			pthread_mutex_unlock(&client->lock);

		}

		if (empty_clients >= clients) {
			break;
		}
	}

	struct timespec t;
	timespec_from_now_us(&t, timeout_us);

	if (received_messages == 0) {
		pthread_cond_timedwait(&self->rx_signal, &self->qlock, &t);

		pthread_mutex_unlock(&self->qlock);

		return -EAGAIN;
	}

	pthread_mutex_unlock(&self->qlock);

	return received_messages;
}

static bool _cmp_peer_id(const void * left, const void * right) {
	return *(uint64_t *)(left) == *(uint64_t *)(right);
}

static uint64_t _hash_peer_id(const void * key) {
	return noncryptographic_hash(key, sizeof(uint64_t));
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
	//orange_id_tree_init(&self->clients);

	if (orange_hashmap_new(&self->clients, sizeof(uint64_t), sizeof(struct orange_srv_ws_client), _cmp_peer_id, _hash_peer_id) != 0) {
		ERROR("orange_ws_server_new: Failed to create new hashmap for clients!\n");
	}

	self->timeout = 50;

	pthread_mutex_init(&self->lock, NULL); 
	pthread_mutex_init(&self->qlock, NULL);
	pthread_mutex_init(&self->rx_window_lock, NULL);
	pthread_cond_init(&self->rx_signal, NULL);
	pthread_cond_init(&self->tx_signal, NULL);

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
