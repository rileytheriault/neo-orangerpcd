/** :ms-top-comment
*
* REWRITTEN BY: Riley J. Theriault (she/her)
* EMAIL: rileyjtheriault@gmail.com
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

#include <libwebsockets.h>

#include <unistd.h>
#include <pthread.h>
#include <sys/prctl.h>
#include <sys/socket.h>

#include "rpc/orange.h"
#include "rpc/json_rpc.h"

#include "utils/internal.h"
#include "utils/crypto/sha256.h"

#include "blobpack/blobpack.h"
#include "blobpack/blob_json_enc_fast.h"

#include "utils/utype/list.h"
#include "utils/utype/utils.h"

static int _orange_srv_ws_frame_new(const struct orange_blob_field * message, struct orange_srv_ws_frame ** out, const uint8_t jsonrpc_flags) {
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

	char * json = NULL;
	size_t json_length = 0;
	if (orange_blob_field_to_json_fast(message, &json, &json_length) != 0) {
		ERROR("_orange_srv_ws_frame_new: Failed to convert binary blob to JSON!\n");
		free(self);
		return -1;
	}

	const size_t frame_size = LWS_SEND_BUFFER_PRE_PADDING + json_length + LWS_SEND_BUFFER_POST_PADDING;

	if (frame_size > ORANGE_WS_MAX_WS_FRAME_SIZE) {
		ERROR("_orange_srv_ws_frame_new: Frame size exceeds limit! Discarding!\n");

		free(json);
		free(self);

		return -1;
	}

	self->length = json_length;
	self->buffer = calloc(1, frame_size);

	if (self->buffer == NULL) {
		ERROR("_orange_srv_ws_frame_new: Failed to allocate buffer for response frame!\n");

		free(json);
		free(self);

		return -1;
	}

	memcpy(self->buffer + LWS_SEND_BUFFER_PRE_PADDING, json, self->length);

	if (jsonrpc_flags & JSONRPC_RESPONSE_FLAGS_SENSITIVE) {
		sha256_explicit_bzero(json, json_length);
	}

	free(json);

	self->sent_bytes = 0;
	self->jsonrpc_flags = jsonrpc_flags;

	*out = self;

	return 0;
}

static int _orange_srv_ws_frame_delete(struct orange_srv_ws_frame ** _self) {
	if (_self == NULL || *_self == NULL) {
		ERROR("_orange_srv_ws_frame_delete: Websocket frame is null!\n");
		return -1;
	}

	struct orange_srv_ws_frame * self = *_self;

	if (self->jsonrpc_flags & JSONRPC_RESPONSE_FLAGS_SENSITIVE) {
		if (self->buffer != NULL) {
			sha256_explicit_bzero(self->buffer + LWS_SEND_BUFFER_PRE_PADDING, self->length);
		}
	}

	free(self->buffer);
	self->buffer = NULL;

	free(self);
	*_self = NULL;

	return 0;
}

static int _orange_srv_ws_client_new(struct orange_srv_ws_client ** out) {
	if (out == NULL) {
		ERROR("_orange_srv_ws_client_new: Param is null!\n");
		return -1;
	}

	struct orange_srv_ws_client * self = calloc(1, sizeof(struct orange_srv_ws_client));
	if (self == NULL) {
		ERROR("_orange_srv_ws_client_new: Failed to allocate memory for websocket client data!\n");
		return -1;
	}

	INIT_LIST_HEAD(&self->rx_queue);
	self->rx_queue_size = 0;

	INIT_LIST_HEAD(&self->tx_queue);
	self->tx_queue_size = 0;

	self->rx_buffer = calloc(ORANGE_WS_CLIENT_RX_BUFFER_SIZE, sizeof(char));
	if (self->rx_buffer == NULL) {
		ERROR("_orange_srv_ws_client_new: Failed to allocate client RX buffer!\n");

		free(self);

		return -1;
	}
	self->rx_buffer_start = 0;

	self->rx_window_tracker = 0;
	self->rx_window_tracker_last_reset = 0;

	self->disconnect = false;
	
	pthread_mutex_init(&self->lock, NULL);

	*out = self;

	return 0;
}

static int _orange_srv_ws_client_delete(struct orange_srv_ws_client ** _self) {
	if (_self == NULL || *_self == NULL) {
		ERROR("_orange_srv_ws_client_delete: Param is null!\n");
		return -1;
	}

	struct orange_srv_ws_client * client = *_self;

	pthread_mutex_lock(&client->lock);

	struct orange_srv_ws_frame * outgoing_frame = NULL;
	struct orange_srv_ws_frame * tmp_frame = NULL;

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

	free(client->rx_buffer);
	client->rx_buffer = NULL;

	free(client->ip_address);
	client->ip_address = NULL;

	pthread_mutex_unlock(&client->lock);
	
	pthread_mutex_destroy(&client->lock);

	free(client);
	*_self = NULL;

	return 0;
}

static uint64_t _generate_peer_id() {
	uint8_t buffer[8] = { 0 };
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

	fclose(urandom);

	uint64_t peer_id = 0;
	memcpy(&peer_id, buffer, sizeof(peer_id));

	return peer_id;
}

// ReSharper disable once CppParameterMayBeConstPtrOrRef
static int _orange_socket_callback(struct lws * wsi, const enum lws_callback_reasons reason, void * _user, void * in, const size_t length) {
	struct orange_srv_ws_client ** user = (struct orange_srv_ws_client **)(_user);

	switch (reason) {
		case LWS_CALLBACK_FILTER_NETWORK_CONNECTION: {
			struct orange_srv_ws * self = (struct orange_srv_ws *)(lws_context_user(lws_get_context(wsi)));

			if (self == NULL) {
				break;
			}

			pthread_mutex_lock(&self->qlock);
			const bool max_clients_reached = (self->clients->size >= ORANGE_WS_MAX_CLIENTS);
			pthread_mutex_unlock(&self->qlock);

			if (max_clients_reached) {
				return -1;
			}

			return 0;
		}
		case LWS_CALLBACK_ESTABLISHED: {
			struct orange_srv_ws * self = (struct orange_srv_ws *)(lws_context_user(lws_get_context(wsi)));

			if (self == NULL) {
				return -1;
			}

			pthread_mutex_lock(&self->qlock);

			const uint64_t peer_id = _generate_peer_id();

			size_t client_idx = 0;
			if (orange_hashmap_emplace(self->clients, &peer_id, NULL, &client_idx) != 0) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_ESTABLISHED): Failed to add client to map!\n");

				pthread_mutex_unlock(&self->qlock);

				return -1;
			}

			struct orange_srv_ws_client_ptr * client_ptr = ORANGE_HASHMAP_GET_INDEX_VALUE(self->clients, client_idx, struct orange_srv_ws_client_ptr);

			struct orange_srv_ws_client * client = NULL;
			if (_orange_srv_ws_client_new(&client) != 0) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_ESTABLISHED): Failed to create new websocket client!\n");

				orange_hashmap_remove(self->clients, &peer_id);

				pthread_mutex_unlock(&self->qlock);

				return -1;
			}

			client_ptr->client = client;

			char hostname[NAME_MAX] = { 0 };
			char ipaddr[NAME_MAX] = { 0 };

			const int32_t socket_fd = lws_get_socket_fd(wsi);
			lws_get_peer_addresses(wsi, socket_fd, hostname, sizeof(hostname), ipaddr, sizeof(ipaddr));
			DEBUG("_orange_socket_callback (LWS_CALLBACK_ESTABLISHED): Connection established! %s %s %llu\n", hostname, ipaddr, peer_id);

			client->wsi = wsi;
			client->peer_id = peer_id;
			client->ip_address = strdup(ipaddr);
			if (client->ip_address == NULL) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_ESTABLISHED): Failed to strdup client ip address!\n");

				_orange_srv_ws_client_delete(&client);
				orange_hashmap_remove(self->clients, &peer_id);

				pthread_mutex_unlock(&self->qlock);

				return -1;
			}

			*user = client;

			pthread_mutex_unlock(&self->qlock);

			lws_callback_on_writable(wsi);

			break; 
		}
		case LWS_CALLBACK_CLOSED: {
			if (user == NULL || *user == NULL) {
				DEBUG("_orange_socket_callback (LWS_CALLBACK_CLOSED): Can't disconnect null client!\n");
				break;
			}

			struct orange_srv_ws * self = (struct orange_srv_ws *)(lws_context_user(lws_get_context(wsi)));

			if (self == NULL) {
				break;
			}

			pthread_mutex_lock(&self->qlock);

			struct orange_srv_ws_client * client = *user;

			const uint64_t peer_id = (*user)->peer_id;
			DEBUG("_orange_socket_callback (LWS_CALLBACK_CLOSED): Client disconnected %p %p %llu\n", _user, client, peer_id);

			size_t client_idx = 0;

			if (_orange_srv_ws_client_delete(&client) != 0) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_CLOSED): Failed to delete websocket client!\n");
			}

			if (orange_hashmap_remove(self->clients, &peer_id) != 0) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_CLOSED): Failed to remove client from map!\n");
			}

			pthread_mutex_unlock(&self->qlock);

			*user = NULL;

			break; 
		}
		case LWS_CALLBACK_SERVER_WRITEABLE: {
			if (user == NULL || *user == NULL) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_SERVER_WRITEABLE): User is null!\n");

				lws_close_reason(wsi, LWS_CLOSE_STATUS_UNEXPECTED_CONDITION, NULL, 0);

				return -1;
			}

			const struct orange_srv_ws * self = (struct orange_srv_ws *)(lws_context_user(lws_get_context(wsi)));

			if (self == NULL) {
				lws_close_reason(wsi, LWS_CLOSE_STATUS_UNEXPECTED_CONDITION, NULL, 0);
				return -1;
			}

			struct orange_srv_ws_client * client = *user;

			pthread_mutex_lock(&client->lock);

			if (client->disconnect) {
				pthread_mutex_unlock(&client->lock);

				lws_close_reason(wsi, LWS_CLOSE_STATUS_POLICY_VIOLATION, NULL, 0);

				return -1;
			}

			while (!list_empty(&client->tx_queue)) {
				struct orange_srv_ws_frame * frame = list_first_entry(&client->tx_queue, struct orange_srv_ws_frame, list);

				if (frame == NULL) {
					ERROR("_orange_socket_callback (LWS_CALLBACK_SERVER_WRITABLE): Frame is null!\n");
					break;
				}

				while (frame->sent_bytes < frame->length && lws_partial_buffered(wsi) != 1) {
					const size_t remaining_bytes = frame->length - frame->sent_bytes;
					if (remaining_bytes > ORANGE_WS_MAX_WS_FRAME_SIZE || frame->sent_bytes > ORANGE_WS_MAX_WS_FRAME_SIZE) {
						ERROR("_orange_socket_callback: (LWS_CALLBACK_SERVER_WRITABLE): Outgoing frame too large!\n");

						if (_orange_srv_ws_frame_delete(&frame) != 0) {
							ERROR("_orange_socket_callback (LWS_CALLBACK_SERVER_WRITABLE): Failed to delete invalid frame!\n");
						}

						pthread_mutex_unlock(&client->lock);

						lws_close_reason(wsi, LWS_CLOSE_STATUS_UNEXPECTED_CONDITION, NULL, 0);

						return -1;
					}

					size_t to_write = remaining_bytes;
					enum lws_write_protocol protocol = frame->sent_bytes > 0 ? LWS_WRITE_CONTINUATION : LWS_WRITE_TEXT;

					if (to_write > 1500) {
						to_write = 1500;
						protocol |= LWS_WRITE_NO_FIN;
					}

					uint8_t * json_start = frame->buffer + LWS_SEND_BUFFER_PRE_PADDING;
					uint8_t * read_ptr = json_start + frame->sent_bytes;

					if (read_ptr < frame->buffer || read_ptr + to_write > json_start + frame->length) {
						ERROR("_orange_socket_callback (LWS_CALLBACK_SERVER_WRIABLE): Read pointer is out of bounds of frame buffer!\n");

						if (_orange_srv_ws_frame_delete(&frame) != 0) {
							ERROR("_orange_socket_callback (LWS_CALLBACK_SERVER_WRITABLE): Failed to delete invalid frame!\n");
						}

						pthread_mutex_unlock(&client->lock);

						lws_close_reason(wsi, LWS_CLOSE_STATUS_UNEXPECTED_CONDITION, NULL, 0);

						return -1;
					}

					const int written = lws_write(wsi, read_ptr, to_write, protocol);

					if (written < 0) {
						ERROR("_orange_socket_callback (LWS_CALLBACK_SERVER_WRITEABLE): Error while sending data over websocket!\n");

						if (_orange_srv_ws_frame_delete(&frame) != 0) {
							ERROR("_orange_socket_callback (LWS_CALLBACK_SERVER_WRITABLE): Failed to delete invalid frame!\n");
						}

						pthread_mutex_unlock(&client->lock);

						lws_close_reason(wsi, LWS_CLOSE_STATUS_UNEXPECTED_CONDITION, NULL, 0);

						return -1;
					}

					frame->sent_bytes += written;

					TRACE("_orange_socket_callback (LWS_CALLBACK_SERVER_WRITEABLE): Sent %zu out of %zu bytes\n", frame->sent_bytes, frame->length);
				}

				if (lws_partial_buffered(wsi) == 1) {
					DEBUG("_orange_socket_callback (LWS_CALLBACK_SERVER_WRITABLE): Partially buffered write!\n");

					pthread_mutex_unlock(&client->lock);

					return 0;
				}

				list_del_init(&frame->list);
				client->tx_queue_size--;

				if (_orange_srv_ws_frame_delete(&frame) != 0) {
					ERROR("_orange_socket_callback (LWS_CALLBACK_SERVER_WRITABLE): Failed to delete sent frame!\n");
				}
			}

			pthread_mutex_unlock(&client->lock);

			break; 
		}
		case LWS_CALLBACK_RECEIVE: {
			if (user == NULL || *user == NULL) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Websocket client is null!\n");

				lws_close_reason(wsi, LWS_CLOSE_STATUS_UNEXPECTED_CONDITION, NULL, 0);

				return -1;
			}

			struct orange_srv_ws * self = (struct orange_srv_ws *)(lws_context_user(lws_get_context(wsi)));

			if (self == NULL) {
				lws_close_reason(wsi, LWS_CLOSE_STATUS_UNEXPECTED_CONDITION, NULL, 0);
				return -1;
			}

			struct orange_srv_ws_client * client = *user;

			pthread_mutex_lock(&client->lock);
			if (client->disconnect) {
				pthread_mutex_unlock(&client->lock);

				lws_close_reason(wsi, LWS_CLOSE_STATUS_POLICY_VIOLATION, NULL, 0);

				return -1;
			}

			if (client->rx_queue_size >= ORANGE_WS_RX_QUEUE_SIZE_LIMIT) {
				INFO("_orange_socket_callback: Client RX queue hit size limit! Disconnecting client!\n");

				pthread_mutex_unlock(&client->lock);

				lws_close_reason(wsi, LWS_CLOSE_STATUS_POLICY_VIOLATION, NULL, 0);

				return -1;
			}
			pthread_mutex_unlock(&client->lock);

			pthread_mutex_lock(&self->rx_window_lock);

			const uint64_t current_timestamp = (uint64_t)(time(NULL));

			if (current_timestamp - self->rx_window_tracker_last_reset >= (uint64_t)(ORANGE_WS_RX_WINDOW_RESET_INTERVAL)) {
				self->rx_window_tracker = 0;
				self->rx_window_tracker_last_reset = current_timestamp;
				self->logged_overload = false;
			}

			if (current_timestamp - client->rx_window_tracker_last_reset >= (uint64_t)(ORANGE_WS_RX_WINDOW_RESET_INTERVAL)) {
				client->rx_window_tracker = 0;
				client->rx_window_tracker_last_reset = current_timestamp;
			}

			if ((self->rx_window_tracker += 1) >= ORANGE_WS_MAX_RX_WINDOW) {
				if (!self->logged_overload) {
					INFO("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Websocket server overloaded! Received %llu requests in %llu second window exceeds limit!\n", self->rx_window_tracker, current_timestamp - self->rx_window_tracker_last_reset);
					self->logged_overload = true;
				}

				pthread_mutex_unlock(&self->rx_window_lock);

				break;
			}

			TRACE("_orange_socket_callback (LWS_CALLBACK_RECEIVE): RX window size is %llu. Last reset %llu seconds ago.\n", self->rx_window_tracker, current_timestamp - self->rx_window_tracker_last_reset);

			pthread_mutex_unlock(&self->rx_window_lock);

			if ((client->rx_window_tracker += 1) >= ORANGE_WS_MAX_CLIENT_RX_WINDOW) {
				INFO("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Websocket server overloaded! Received %llu requests from single client in %llu second window exceeds limit! Disconnecting client!\n", client->rx_window_tracker, current_timestamp - client->rx_window_tracker_last_reset);

				lws_close_reason(wsi, LWS_CLOSE_STATUS_POLICY_VIOLATION, NULL, 0);

				return -1;
			}

			pthread_mutex_lock(&client->lock);

			if (client->rx_buffer_start + length >= ORANGE_WS_CLIENT_RX_BUFFER_SIZE) {
				client->rx_buffer_start = 0;

				pthread_mutex_unlock(&client->lock);

				struct orange_jsonrpc_response * error_response = NULL;
				if (orange_jsonrpc_response_new(&error_response) != 0) {
					ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Failed to create new JSON-RPC response error response for oversized message!\n");
					lws_close_reason(wsi, LWS_CLOSE_STATUS_UNEXPECTED_CONDITION, NULL, 0);
					return -1;
				}

				if (orange_jsonrpc_response_initialize(error_response, client->peer_id) != 0) {
					ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Failed to initialize new JSON-RPC response error response for oversized message!\n");
					orange_jsonrpc_response_delete(&error_response);
					lws_close_reason(wsi, LWS_CLOSE_STATUS_UNEXPECTED_CONDITION, NULL, 0);
					return -1;
				}

				error_response->status = JSONRPC_RESPONSE_STATUS_ENUMERATION_SKIPPED;
				orange_blob_add_jsonrpc_error(&error_response->message->buf, JSONRPC_ERROR_MESSAGE_TOO_LARGE);

				if (orange_jsonrpc_response_complete(error_response) != 0) {
					ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Failed to complete new JSON-RPC error response for oversized message!\n");
					orange_jsonrpc_response_delete(&error_response);
					lws_close_reason(wsi, LWS_CLOSE_STATUS_UNEXPECTED_CONDITION, NULL, 0);
					return -1;
				}

				if (orange_server_send(&self->api, error_response) != 0) {
					ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Failed to send JSON-RPC error response for oversized message!\n");
					orange_jsonrpc_response_delete(&error_response);
					lws_close_reason(wsi, LWS_CLOSE_STATUS_UNEXPECTED_CONDITION, NULL, 0);
					return -1;
				}

				if (orange_jsonrpc_response_delete(&error_response) != 0) {
					ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Failed to delete JSON-RPC error response for oversized message!\n");
					lws_close_reason(wsi, LWS_CLOSE_STATUS_UNEXPECTED_CONDITION, NULL, 0);
					return -1;
				}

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

			struct orange_message * incoming_message = NULL;

			if (orange_message_new(&incoming_message) != 0) {
				ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Failed to create new incoming message for client!\n");

				pthread_mutex_unlock(&client->lock);

				lws_close_reason(wsi, LWS_CLOSE_STATUS_UNEXPECTED_CONDITION, NULL, 0);

				return -1;
			}

			if (!JSON_check_string(self->jc, client->rx_buffer) || !orange_blob_put_json(&incoming_message->buf, client->rx_buffer)) {
				pthread_mutex_unlock(&client->lock);

				if (orange_message_delete(&incoming_message) != 0) {
					ERROR("_orange_socket_callback: (LWS_CALLBACK_RECEIVE): Failed to delete invalid incoming message!\n");
					lws_close_reason(wsi, LWS_CLOSE_STATUS_UNEXPECTED_CONDITION, NULL, 0);
					return -1;
				}

				struct orange_jsonrpc_response * error_response = NULL;
				if (orange_jsonrpc_response_new(&error_response) != 0) {
					ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Failed to create new JSON-RPC response for JSON parse error response!\n");
					lws_close_reason(wsi, LWS_CLOSE_STATUS_UNEXPECTED_CONDITION, NULL, 0);
					return -1;
				}

				if (orange_jsonrpc_response_initialize(error_response, client->peer_id) != 0) {
					ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Failed to initialize new JSON-RPC response for JSON parse error response!\n");
					orange_jsonrpc_response_delete(&error_response);
					lws_close_reason(wsi, LWS_CLOSE_STATUS_UNEXPECTED_CONDITION, NULL, 0);
					return -1;
				}

				error_response->status = JSONRPC_RESPONSE_STATUS_ENUMERATION_SKIPPED;
				orange_blob_add_jsonrpc_error(&error_response->message->buf, JSONRPC_ERROR_PARSE_ERROR);

				if (orange_jsonrpc_response_complete(error_response) != 0) {
					ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Failed to complete new JSON-RPC response for JSON parse error response!\n");
					orange_jsonrpc_response_delete(&error_response);
					lws_close_reason(wsi, LWS_CLOSE_STATUS_UNEXPECTED_CONDITION, NULL, 0);
					return -1;
				}

				if (orange_server_send(&self->api, error_response) != 0) {
					ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Failed to send JSON-RPC parse error response!\n");
					orange_jsonrpc_response_delete(&error_response);
					lws_close_reason(wsi, LWS_CLOSE_STATUS_UNEXPECTED_CONDITION, NULL, 0);
					return -1;
				}

				if (orange_jsonrpc_response_delete(&error_response) != 0) {
					ERROR("_orange_socket_callback (LWS_CALLBACK_RECEIVE): Failed to delete JSON-RPC parse error response!\n");
					lws_close_reason(wsi, LWS_CLOSE_STATUS_UNEXPECTED_CONDITION, NULL, 0);
					return -1;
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
		default: { 
			break;
		}
	}

	return 0; 
}

static void _websocket_destroy(const orange_server_t server) {
	struct orange_srv_ws * self = container_of(server, struct orange_srv_ws, api);

	pthread_mutex_lock(&self->lock); 
	self->shutdown = true; 
	lws_cancel_service(self->ctx); 
	pthread_mutex_unlock(&self->lock); 

	LOG("_websocket_destroy: Joining worker thread..\n");
	pthread_join(self->thread, NULL);

	if (self->ctx != NULL) {
		lws_context_destroy(self->ctx);
	}

	pthread_mutex_destroy(&self->qlock); 
	pthread_mutex_destroy(&self->lock);
	pthread_mutex_destroy(&self->rx_window_lock);
	pthread_cond_destroy(&self->rx_signal);

	ORANGE_HASHMAP_FOR_EACH_NOT_EMPTY(self->clients) {
		struct orange_srv_ws_client_ptr * client_ptr = ORANGE_HASHMAP_GET_INDEX_VALUE(self->clients, i, struct orange_srv_ws_client_ptr);

		if (client_ptr->client == NULL) {
			ERROR("_websocket_destroy: Null client in map!\n");
			continue;
		}

		if (_orange_srv_ws_client_delete(&client_ptr->client) != 0) {
			ERROR("_websocket_destroy: Failed to delete websocket client!\n");
		}
	}

	if (orange_hashmap_delete(&self->clients) != 0) {
		ERROR("_websocket_destroy: Failed to delete client map!\n");
	}

	JSON_check_free(&self->jc); 

	free(self->protocols);
	free(self);

	LOG("_websocket_destroy: Websocket server successfully cleaned up.\n");
}

static bool _url_scanf(const char * url, char * proto, char * host, int * port, char * page){
	if (sscanf(url, "%99[^:]://%99[^:]:%i/%199[^\n]", proto, host, port, page) == 4) return true;
	if (sscanf(url, "%99[^:]://%99[^/]/%199[^\n]", proto, host, page) == 3) return true;
	if (sscanf(url, "%99[^:]://%99[^:]:%i[^\n]", proto, host, port) == 3) return true;
	if (sscanf(url, "%99[^:]://%99[^\n]", proto, host) == 2) return true;
	return false;
}

#include <arpa/inet.h>
#include <net/if.h>
#include <ifaddrs.h>

static int _find_interface_from_ip(const char * ip, char * ifname_buf, const size_t ifname_buf_size) {
	if (ip == NULL || ifname_buf == NULL || ifname_buf_size == 0) {
		ERROR("_find_interface_from_ip: Param is null!\n");
		return -1;
	}

	const size_t ip_length = strlen(ip);
	if (ip_length == 0 || ip_length > NI_MAXHOST) {
		ERROR("_find_interface_from_ip: IP address length is invalid! \n");
		return -1;
	}

	struct ifaddrs * addresses = NULL;

	const int getifaddrs_status = getifaddrs(&addresses);

	if (getifaddrs_status != 0) {
		ERROR("_find_interface_from_ip: getifaddrs() returned non 0 status code! Error: %s\n", gai_strerror(getifaddrs_status));
		return -1;
	}

	if (addresses == NULL) {
		ERROR("_find_interface_from_ip: getifaddrs() returned null address list!\n");
		return -1;
	}

	for (const struct ifaddrs * address = addresses; address != NULL; address = address->ifa_next) {
		if (address->ifa_addr == NULL) {
			continue;
		}

		const int family = address->ifa_addr->sa_family;

		if ((address->ifa_flags & IFF_UP) && (family == AF_INET || family == AF_INET6)) {
			char hostname[NI_MAXHOST + 1] = { 0 };

			const socklen_t socket_addr_len = family == AF_INET ? sizeof(struct sockaddr_in) : sizeof(struct sockaddr_in6);

			const int getnameinfo_status = getnameinfo(address->ifa_addr, socket_addr_len, hostname, sizeof(hostname), NULL, 0, NI_NUMERICHOST);

			if (getnameinfo_status != 0) {
				ERROR("_find_interface_from_ip: getnameinfo() returned non 0 status code! Error: %s\n", gai_strerror(getnameinfo_status));
				continue;
			}

			if (strcmp(ip, hostname) != 0) {
				continue;
			}

			const size_t ifname_len = strlen(address->ifa_name);

			if (ifname_len + 1 > ifname_buf_size) {
				ERROR("_find_interface_from_ip: getnameinfo() interface name is larger than interface name buffer! Length: %zu. Buffer size: %zu\n", ifname_len, ifname_buf_size);
				break;
			}

			strncpy(ifname_buf, address->ifa_name, ifname_buf_size);
			ifname_buf[ifname_len] = '\0';

			if (addresses != NULL) {
				freeifaddrs(addresses);
			}

			return 0;
		}
	}

	if (addresses != NULL) {
		freeifaddrs(addresses);
	}

	return -ENOENT; 
}

static int _websocket_listen(const orange_server_t server, const char * path) {
	struct orange_srv_ws * self = container_of(server, struct orange_srv_ws, api);
	struct lws_context_creation_info info = { 0 };

	char proto[NAME_MAX] = { 0 };
	char ip[NAME_MAX] = { 0 };
	char file[NAME_MAX] = { 0 };
	char ifname[NAME_MAX] = { 0 };

	int port = 5303;

	if (!_url_scanf(path, proto, ip, &port, file)) {
		ERROR("_websocket_listen: Could not parse url: %s\n", path);
		return -1; 
	}

	if (_find_interface_from_ip(ip, ifname, sizeof(ifname)) != 0) {
		ERROR("_websocket_listen: Could not find interface on which to listen for '%s' when creating websocket!\n", ip);
		return -1;
	}

	if (strlen(ifname) == 0) {
		ERROR("_websocket_listen: Interface name length is 0!\n");
		return -1;
	}

	LOG("_websocket_listen: Starting JSON-RPC websocket server on %s:%d\n", ifname, port);

	static const struct lws_http_mount http_mount = {
		.mount_next = NULL,
		.mountpoint = "/",
		.origin = "/www",
		.def = "index.html",
		.protocol = "http",
		.origin_protocol = LWSMPRO_FILE,
		.mountpoint_len = 1
	};

	info.port = port;
	info.iface = ifname;
	info.gid = -1;
	info.uid = -1;
	info.user = self;
	info.protocols = self->protocols;
	info.mounts = &http_mount,
	info.options = LWS_SERVER_OPTION_VALIDATE_UTF8;

	pthread_mutex_lock(&self->lock);
	self->ctx = lws_create_context(&info);
	pthread_mutex_unlock(&self->lock);

	return 0;
}

static void * _websocket_server_thread(void * _self) {
	struct orange_srv_ws * self = (struct orange_srv_ws *)(_self);

	prctl(PR_SET_NAME, "ws_server");

	pthread_mutex_lock(&self->lock);

	while (!self->shutdown) {
		if (self->ctx != NULL) {
			pthread_mutex_unlock(&self->lock);
			lws_service(self->ctx, 50);
			pthread_mutex_lock(&self->lock);

			pthread_mutex_lock(&self->qlock);

			const size_t num_clients = self->clients->size;
			if (num_clients == 0) {
				pthread_mutex_unlock(&self->qlock);
				continue;
			}

			size_t clients_served = 0;

			ORANGE_HASHMAP_FOR_EACH_NOT_EMPTY(self->clients) {
				if (clients_served >= num_clients) {
					break;
				}

				const struct orange_srv_ws_client_ptr * client_ptr = ORANGE_HASHMAP_GET_INDEX_VALUE(self->clients, i, struct orange_srv_ws_client_ptr);

				if (client_ptr->client == NULL) {
					ERROR("_websocket_server_thread: Client is null!\n");
					continue;
				}

				if (!list_empty(&client_ptr->client->tx_queue)) {
					lws_callback_on_writable(client_ptr->client->wsi);
				}

				clients_served++;
			}

			pthread_mutex_unlock(&self->qlock);
		} else {
			pthread_mutex_unlock(&self->lock); 
			usleep(5000);
			pthread_mutex_lock(&self->lock); 
		}
	}

	pthread_mutex_unlock(&self->lock);

	pthread_exit(NULL);
	return NULL;
}

static int _websocket_send(const orange_server_t server, const struct orange_jsonrpc_response * response) {
	if (server == NULL || response == NULL) {
		ERROR("_websocket_send: Param is null!\n");
		return -1;
	}

	struct orange_srv_ws * self = container_of(server, struct orange_srv_ws, api);

	if (self->ctx == NULL) {
		ERROR("_websocket_send: lws context is null!\n");
		return -1;
	}

	const struct orange_message * message = response->message;

	if (message->peer == 0) {
		pthread_mutex_lock(&self->qlock);

		ORANGE_HASHMAP_FOR_EACH_NOT_EMPTY(self->clients) {
			const struct orange_srv_ws_client_ptr * client_ptr = ORANGE_HASHMAP_GET_INDEX_VALUE(self->clients, i, struct orange_srv_ws_client_ptr);
			struct orange_srv_ws_client * client = client_ptr->client;

			if (client == NULL) {
				continue;
			}

			pthread_mutex_lock(&client->lock);

			if (client->disconnect) {
				pthread_mutex_unlock(&client->lock);
				continue;
			}

			if (client->tx_queue_size > ORANGE_WS_TX_QUEUE_SIZE_LIMIT) {
				INFO("_websocket_send: Client TX queue size reached 50 frames! Disconnecting client!!\n");

				client->disconnect = true;
				pthread_mutex_unlock(&client->lock);

				pthread_mutex_unlock(&self->qlock);
				if (client->wsi != NULL) {
					lws_callback_on_writable(client->wsi);
				}
				pthread_mutex_lock(&self->qlock);

				continue;
			}

			struct orange_srv_ws_frame * frame = NULL;

			if (_orange_srv_ws_frame_new(orange_blob_field_first_child(orange_blob_head(&message->buf)), &frame, response->flags) != 0) {
				ERROR("_websocket_send: Failed to create new websocket frame!\n");

				pthread_mutex_unlock(&client->lock);
				pthread_mutex_unlock(&self->qlock);

				return -1;
			}

			list_add_tail(&frame->list, &client->tx_queue);
			client->tx_queue_size++;

			pthread_mutex_unlock(&client->lock);
		}

		pthread_mutex_unlock(&self->qlock);
	} else {
		pthread_mutex_lock(&self->qlock);

		size_t client_idx = 0;
		if (orange_hashmap_find(self->clients, &message->peer, &client_idx) != 0) {
			ERROR("_websocket_send: Failed to find client for outgoing response!\n");

			pthread_mutex_unlock(&self->qlock);

			return -1;
		}

		const struct orange_srv_ws_client_ptr * client_ptr = ORANGE_HASHMAP_GET_INDEX_VALUE(self->clients, client_idx, struct orange_srv_ws_client_ptr);
		struct orange_srv_ws_client * client = client_ptr->client;

		pthread_mutex_unlock(&self->qlock);

		if (client == NULL) {
			ERROR("_websocket_send: Client is null!\n");
			return -1;
		}

		pthread_mutex_lock(&client->lock);

		if (client->disconnect) {
			pthread_mutex_unlock(&client->lock);

			if (client->wsi != NULL) {
				lws_callback_on_writable(client->wsi);
			}

			return -1;
		}

		if (client->tx_queue_size > 50) {
			INFO("_websocket_send: Client TX queue size reached 50 frames! Disconnecting client!!\n");

			client->disconnect = true;

			pthread_mutex_unlock(&client->lock);

			if (client->wsi != NULL) {
				lws_callback_on_writable(client->wsi);
			}

			return -1;
		}

		struct orange_srv_ws_frame * frame = NULL;

		if (_orange_srv_ws_frame_new(orange_blob_field_first_child(orange_blob_head(&message->buf)), &frame, response->flags) != 0) {
			ERROR("_websocket_send: Failed to create new websocket frame!\n");

			pthread_mutex_unlock(&client->lock);

			return -1;
		}

		list_add_tail(&frame->list, &client->tx_queue);
		client->tx_queue_size++;

		pthread_mutex_unlock(&client->lock);
	}

	lws_cancel_service(self->ctx);

	return 0; 
}

static int _websocket_send_to(const orange_server_t server, const struct orange_jsonrpc_response * response, struct orange_srv_ws_client * client) {
	if (server == NULL || response == NULL || client == NULL) {
		ERROR("_websocket_send_to: Param is null!\n");
		return -1;
	}

	const struct orange_srv_ws * self = container_of(server, struct orange_srv_ws, api);

	if (self->ctx == NULL) {
		ERROR("_websocket_send_to: lws context is null!\n");
		return -1;
	}

	pthread_mutex_lock(&client->lock);

	if (client->disconnect) {
		pthread_mutex_unlock(&client->lock);

		if (client->wsi != NULL) {
			lws_callback_on_writable(client->wsi);
		}

		return -1;
	}

	if (client->tx_queue_size > 50) {
		INFO("_websocket_send_to: Client TX queue size reached 50 frames! Disconnecting client!!\n");

		client->disconnect = true;

		pthread_mutex_unlock(&client->lock);

		if (client->wsi != NULL) {
			lws_callback_on_writable(client->wsi);
		}

		return -1;
	}

	struct orange_srv_ws_frame * frame = NULL;

	if (_orange_srv_ws_frame_new(orange_blob_field_first_child(orange_blob_head(&response->message->buf)), &frame, response->flags) != 0) {
		ERROR("_websocket_send_to: Failed to create new websocket frame!\n");

		pthread_mutex_unlock(&client->lock);

		return -1;
	}

	list_add_tail(&frame->list, &client->tx_queue);
	client->tx_queue_size++;

	pthread_mutex_unlock(&client->lock);

	lws_cancel_service(self->ctx);

	return 0;
}

static int64_t _websocket_recv(const orange_server_t server, const uint64_t timeout_us, void * rpc, int (*rpc_callback)(void *, struct orange_srv_ws_client *, struct orange_message *)) {
	struct orange_srv_ws * self = container_of(server, struct orange_srv_ws, api);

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

		if (self->clients->size == 0) {
			break;
		}

		ORANGE_HASHMAP_FOR_EACH_NOT_EMPTY(self->clients) {
			if (clients >= self->clients->size) {
				break;
			}

			const struct orange_srv_ws_client_ptr * client_ptr = ORANGE_HASHMAP_GET_INDEX_VALUE(self->clients, i, struct orange_srv_ws_client_ptr);
			struct orange_srv_ws_client * client = client_ptr->client;

			if (client == NULL) {
				ERROR("_websocket_recv: Null client in map!\n");
				continue;
			}

			clients++;

			pthread_mutex_lock(&client->lock);

			if (client->disconnect) {
				pthread_mutex_unlock(&client->lock);
				pthread_mutex_unlock(&self->qlock);

				if (client->wsi != NULL) {
					lws_callback_on_writable(client->wsi);
				}

				return -1;
			}

			if (list_empty(&client->rx_queue)) {
				pthread_mutex_unlock(&client->lock);

				empty_clients++;

				continue;
			}

			struct orange_message * incoming_message = list_first_entry(&client->rx_queue, struct orange_message, list);

			list_del_init(&incoming_message->list);
			client->rx_queue_size--;

			pthread_mutex_unlock(&client->lock);

			rpc_callback(rpc, client, incoming_message);

			received_messages++;
		}

		if (empty_clients >= clients) {
			break;
		}
	}

	if (received_messages == 0) {
		pthread_cond_wait(&self->rx_signal, &self->qlock);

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
	return *(uint64_t *)(key);
}

orange_server_t orange_ws_server_new() {
	struct orange_srv_ws * self = calloc(1, sizeof(struct orange_srv_ws));
	if (self == NULL) {
		ERROR("orange_ws_server_new: Failed to allocate new websocket server state!\n");
		return NULL;
	}

	self->protocols = calloc(3, sizeof(struct lws_protocols));
	if (self->protocols == NULL) {
		ERROR("orange_ws_server_new: Failed to allocate lws protocols!\n");
		free(self);
		return NULL;
	}

	self->protocols[0] = (struct lws_protocols) {
		.name = "rpc",
		.callback = _orange_socket_callback,
		.per_session_data_size = sizeof(struct orange_srv_ws_client *)
	};

	self->protocols[1] = (struct lws_protocols) {
		.name = "http",
		.callback = lws_callback_http_dummy
	};

	self->rx_window_tracker = 0;
	self->rx_window_tracker_last_reset = 0;
	self->logged_overload = false;

	if (orange_hashmap_new(&self->clients, sizeof(uint64_t), sizeof(struct orange_srv_ws_client_ptr), _cmp_peer_id, _hash_peer_id) != 0) {
		ERROR("orange_ws_server_new: Failed to create new hashmap for clients!\n");

		free(self->protocols);
		free(self);

		return NULL;
	}

	self->timeout = 50;

	pthread_mutex_init(&self->lock, NULL);
	pthread_mutex_init(&self->qlock, NULL);
	pthread_mutex_init(&self->rx_window_lock, NULL);
	pthread_cond_init(&self->rx_signal, NULL);

	static const struct orange_server_api api = {
		.destroy = _websocket_destroy,
		.listen = _websocket_listen,
		.send = _websocket_send,
		.send_to = _websocket_send_to,
		.recv = _websocket_recv
	};

	self->api = &api;
	self->jc = JSON_check_new(10);

	pthread_create(&self->thread, NULL, _websocket_server_thread, self);

	return &self->api; 
}
