/** :ms-top-comment
* FILE ............... src/orange_rpc.c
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
* subject to the following conditions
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
#include <pthread.h>
#include <unistd.h>
#include <syslog.h>
#include <sys/prctl.h>

#include "orange.h"
#include "orange_rpc.h"
#include "orange_eq.h"
#include "../utils/internal.h"
#include "../websocket/orange_ws_server.h"

#include "json_rpc.h"

#define WORKER_TIMEOUT_US 10000000UL

struct request_record {
	struct avl_node avl; 
	char *name; 
	struct timespec ts_expired; 
};

static int _rpcmsg_parse_message(struct blob * message, uint32_t * request_id, const char ** method_name, const struct blob_field ** params, struct blob * response_buffer) {
	if (message == NULL) {
		ERROR("_rpcmsg_parse_message: Incoming message is null!\n");
		return -1;
	}

	if (response_buffer == NULL) {
		ERROR("_rpcmsg_parse_message: Response buffer is null!\n");
		return -1;
	}

	if (request_id == NULL || method_name == NULL || params == NULL) {
		ERROR("_rpcmsg_parse_message: Param was null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	struct blob_policy policy[] = {
		{ .name = "jsonrpc", .type = BLOB_FIELD_STRING, .value = NULL },
		{ .name = "id", .type = BLOB_FIELD_INT32, .value = NULL },
		{ .name = "method", .type = BLOB_FIELD_STRING, .value = NULL },
		{ .name = "params", .type = BLOB_FIELD_ARRAY, .value = NULL }
	};

	const struct blob_field * blob = blob_field_first_child(blob_head(message));

	if (blob_field_parse_table_values(blob, policy, 4) != 0) {
		ERROR("_rpcmsg_parse_message: Failed to parse incoming JSON-RPC message!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_REQUEST);

		return -1;
	}

	if (policy[0].value == NULL) {
		ERROR("_rpcmsg_parse_message: JSON-RPC version missing from incoming JSON-RPC message!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_REQUEST);

		return -1;
	}

	if (policy[1].value == NULL) {
		ERROR("_rpcmsg_parse_message: Request ID missing from incoming JSON-RPC message!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_REQUEST);

		return -1;
	}

	if (policy[2].value == NULL) {
		ERROR("_rpcmsg_parse_message: Method name missing from incoming JSON-RPC message!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_REQUEST);

		return -1;
	}

	if (policy[3].value == NULL) {
		ERROR("_rpcmsg_parse_message: Parameters missing from incoming JSON-RPC message!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_REQUEST);

		return -1;
	}

	const char * client_jsonrpc_version = blob_field_get_string(policy[0].value);
	if (client_jsonrpc_version == NULL) {
		ERROR("_rpcmsg_parse_message: JSON-RPC version missing from incoming JSON-RPC message!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_REQUEST);

		return -1;
	}

	const size_t client_jsonrpc_version_length = strlen(client_jsonrpc_version);
	const size_t server_jsonrpc_version_length = strlen(SERVER_JSONRPC_VERSION);

	if (client_jsonrpc_version_length != server_jsonrpc_version_length) {
		ERROR("_rpcmsg_parse_message: Invalid JSON-RPC %s version length!\n", SERVER_JSONRPC_VERSION);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_REQUEST);

		return -1;
	}

	if (strncmp(client_jsonrpc_version, SERVER_JSONRPC_VERSION, server_jsonrpc_version_length) != 0) {
		ERROR("_rpcmsg_parse_message: Client JSON-RPC version incompatable with server!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_REQUEST);

		return -1;
	}

	*request_id = blob_field_get_int(policy[1].value);
	*method_name = blob_field_get_string(policy[2].value);
	*params = policy[3].value;

	if (*method_name == NULL || *params == NULL) {
		ERROR("_rpcmsg_parse_message: Failed to parse incoming JSON-RPC message!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_REQUEST);

		return -1;
	}

	return 0;
}

static int _rpcmsg_parse_call(const struct blob_field * params, const char ** sid, const char ** object, const char ** method, const struct blob_field ** args, struct blob * response_buffer) {
	if (response_buffer == NULL) {
		ERROR("_rpcmsg_parse_call: Response buffer is null!\n");
		return -1;
	}

	if (params == NULL || sid == NULL || object == NULL || method == NULL) {
		ERROR("_rpcmsg_parse_call: Param was null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	struct blob_policy policy[] = {
		{ .type = BLOB_FIELD_STRING, .value = NULL }, // sid
		{ .type = BLOB_FIELD_STRING, .value = NULL }, // object
		{ .type = BLOB_FIELD_STRING, .value = NULL }, // method
		{ .type = BLOB_FIELD_TABLE, .value = NULL } // args
	};

	if (blob_field_parse_array_values(params, policy, 4) != 0) {
		ERROR("_rpcmsg_parse_call: Failed to parse incoming JSON-RPC call request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	if (policy[0].value == NULL || policy[1].value == NULL || policy[2].value == NULL || policy[3].value == NULL) {
		ERROR("_rpcmsg_parse_call: Failed to parse incoming JSON-RPC call request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	*sid = blob_field_get_string(policy[0].value);
	*object = blob_field_get_string(policy[1].value);
	*method = blob_field_get_string(policy[2].value);
	*args = policy[3].value;

	if (*sid == NULL || *object == NULL || *method == NULL) {
		ERROR("_rpcmsg_parse_call: Failed to parse incoming JSON-RPC call request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	return 0;
}

static int _rpcmsg_parse_list(const struct blob_field * params, const char ** sid, const char ** path, struct blob * response_buffer) {
	if (response_buffer == NULL) {
		ERROR("_rpcmsg_parse_list: Response buffer is null!\n");
		return -1;
	}

	if (params == NULL || sid == NULL || path == NULL) {
		ERROR("_rpcmsg_parse_list: Param is null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	struct blob_policy policy[] = {
		{ .type = BLOB_FIELD_STRING, .value = NULL }, // sid
		{ .type = BLOB_FIELD_STRING, .value = NULL } // path
	};

	if (blob_field_parse_array_values(params, policy, 2) != 0) {
		ERROR("_rpcmsg_parse_list: Failed to parse incoming JSON-RPC list request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	if (policy[0].value == NULL || policy[1].value == NULL) {
		ERROR("_rpcmsg_parse_list: Failed to parse incoming JSON-RPC list request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	*sid = blob_field_get_string(policy[0].value);
	*path = blob_field_get_string(policy[1].value);

	if (*sid == NULL || *path == NULL) {
		ERROR("_rpcmsg_parse_list: Failed to parse incoming JSON-RPC list request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	return 0;
}

static int _rpcmsg_parse_challenge(const struct blob_field * params, const char ** username, struct blob * response_buffer) {
	if (response_buffer == NULL) {
		ERROR("_rpcmsg_parse_challenge: Response buffer is null!\n");
		return -1;
	}

	if (params == NULL || username == NULL) {
		ERROR("_rpcmsg_parse_challenge: Param is null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	struct blob_policy policy[] = {
		{ .type = BLOB_FIELD_STRING, .value = NULL } // username
	};

	if (blob_field_parse_array_values(params, policy, 1) != 0) {
		ERROR("_rpcmsg_parse_challenge: Failed to parse incoming JSON-RPC challenge request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	if (policy[0].value == NULL) {
		ERROR("_rpcmsg_parse_challenge: Failed to parse incoming JSON-RPC challenge request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	*username = blob_field_get_string(policy[0].value);

	if (*username == NULL) {
		ERROR("_rpcmsg_parse_challenge: Failed to parse incoming JSON-RPC challenge request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	return 0;
}

static int _rpcmsg_parse_login(const struct blob_field * params, const char ** username, const char ** client_response, const char ** client_challenge, struct blob * response_buffer) {
	if (response_buffer == NULL) {
		ERROR("_rpcmsg_parse_login: Response buffer is null!\n");
		return -1;
	}

	if (params == NULL || username == NULL || client_response == NULL || client_challenge == NULL) {
		ERROR("_rpcmsg_parse_login: Param is null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	struct blob_policy policy[] = {
		{ .type = BLOB_FIELD_STRING, .value = NULL }, // username
		{ .type = BLOB_FIELD_STRING, .value = NULL }, // challenge response
		{ .type = BLOB_FIELD_STRING, .value = NULL } // client challenge
	};

	if (blob_field_parse_array_values(params, policy, 3) != 0) {
		ERROR("_rpcmsg_parse_login: Failed to parse incoming JSON-RPC login request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	if (policy[0].value == NULL || policy[1].value == NULL || policy[2].value == NULL) {
		ERROR("_rpcmsg_parse_login: Failed to parse incoming JSON-RPC login request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	*username = blob_field_get_string(policy[0].value);
	*client_response = blob_field_get_string(policy[1].value);
	*client_challenge = blob_field_get_string(policy[2].value);

	if (*username == NULL || *client_response == NULL || *client_challenge == NULL) {
		ERROR("_rpcmsg_parse_login: Failed to parse incoming JSON-RPC login request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	return 0;
}

static int _rpcmsg_parse_logout(const struct blob_field * params, const char ** sid, struct blob * response_buffer) {
	if (response_buffer == NULL) {
		ERROR("_rpcmsg_parse_logout: Response buffer is null!\n");
		return -1;
	}

	if (params == NULL || sid == NULL) {
		ERROR("_rpcmsg_parse_logout: Param was null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	struct blob_policy policy[] = {
		{ .type = BLOB_FIELD_STRING, .value = NULL }, // sid
	};

	if (blob_field_parse_array_values(params, policy, 1) != 0) {
		ERROR("_rpcmsg_parse_logout: Failed to parse incoming JSON-RPC logout request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	if (policy[0].value == NULL) {
		ERROR("_rpcmsg_parse_logout: Failed to parse incoming JSON-RPC logout request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	*sid = blob_field_get_string(policy[0].value);

	if (*sid == NULL) {
		ERROR("_rpcmsg_parse_logout: Failed to parse incoming JSON-RPC logout request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	return 0;
}

#define DEFERRED_STATUS -2000

static int _orange_rpc_process_request(struct orange_rpc * self, struct orange_message * incoming_message, struct orange_jsonrpc_response ** outgoing_response) {
	struct timespec tss, tse;

	if (self == NULL) {
		ERROR("_orange_rpc_process_requests: Self is null!\n");
		return -1;
	}

	if (incoming_message == NULL || outgoing_response == NULL) {
		return -EOF;
	}

	if (incoming_message->buf.buf == NULL) {
		return -1;
	}

	if(orange_debug_level >= JUCI_DBG_DEBUG){
		DEBUG("_orange_rpc_process_requests: Got message from %llu: ", incoming_message->peer);
		blob_dump_json(&incoming_message->buf);
	}

	struct orange_jsonrpc_response * jsonrpc_response = NULL;

	if (orange_jsonrpc_response_new(&jsonrpc_response) != 0) {
		ERROR("_orange_rpc_process_requests: Failed to create new JSON-RPC response!\n");
		return -1;
	}

	struct orange_message * result = jsonrpc_response->message;

	if (result == NULL) {
		ERROR("_orange_rpc_process_requests: Failed to create new JSON-RPC response message!\n");
		return -1;
	}

	if (orange_jsonrpc_response_initialize(jsonrpc_response, incoming_message->peer) != 0) {
		ERROR("_orange_rpc_process_requests: Failed to initialize JSON-RPC response!\n");

		orange_jsonrpc_response_delete(&jsonrpc_response);

		return -1;
	}

	uint32_t request_id = 0;
	const char * rpc_method = NULL;
	struct blob_field * params = NULL;

	if (_rpcmsg_parse_message(&incoming_message->buf, &request_id, &rpc_method, (const struct blob_field **)(&params), &result->buf) != 0) {
		jsonrpc_response->status = JSONRPC_RESPONSE_STATUS_ENUMERATION_SKIPPED;
		orange_jsonrpc_response_complete(jsonrpc_response);

		*outgoing_response = jsonrpc_response;

		return 0;
	}

	orange_jsonrpc_response_enumerate(jsonrpc_response, request_id);

	if (strcmp(rpc_method, "call") == 0) {
		const char * sid = NULL;
		const char * object = NULL;
		const char * method = NULL;
		const struct blob_field * request_arguments_list = NULL;

		if (_rpcmsg_parse_call(params, &sid, &object, &method, &request_arguments_list, &result->buf) == 0) {
			if (orange_call(self->ctx, sid, object, method, incoming_message, jsonrpc_response) == 1) {
				return DEFERRED_STATUS; // Deferred thread frees incoming message and jsonrpc response
			}
		}
	} else if (strcmp(rpc_method, "list") == 0) {
		const char * sid = NULL;
		const char * path = NULL;

		if (_rpcmsg_parse_list(params, &sid, &path, &result->buf) == 0) {
			orange_list(self->ctx, sid, path, &result->buf);
		}
	} else if (strcmp(rpc_method, "challenge") == 0) {
		const char * username = NULL;

		if (_rpcmsg_parse_challenge(params, &username, &result->buf) == 0) {
			char salt[32];

			if (orange_get_salt(self->ctx, username, salt, sizeof(salt)) == 0) {
				char peer_id[64];
				snprintf(peer_id, sizeof(peer_id), "%llu", incoming_message->peer);

				struct orange_challenge * challenge = NULL;
				if (orange_create_challenge(self->ctx, username, peer_id, &challenge) == 0) {
					blob_put_string(&result->buf, "result");
					const blob_offset_t challenge_result_table = blob_open_table(&result->buf);

					blob_put_string(&result->buf, "token");
					blob_put_string(&result->buf, challenge->server_challenge);

					blob_put_string(&result->buf, "salt");
					blob_put_string(&result->buf, salt);

					blob_close_table(&result->buf, challenge_result_table);
				} else {
					ERROR("_orange_rpc_process_requests: Failed to create challenge for user %s!\n", username);

					orange_blob_add_jsonrpc_error(&result->buf, JSONRPC_ERROR_INTERNAL_ERROR);
				}
			} else {
				orange_blob_add_jsonrpc_error(&result->buf, JSONRPC_ERROR_INVALID_PARAMS);
			}
		}
	} else if (strcmp(rpc_method, "login") == 0) {
		const char * username = NULL;
		const char * client_response = NULL;
		const char * client_challenge = NULL;

		if (_rpcmsg_parse_login(params, &username, &client_response, &client_challenge, &result->buf) == 0) {
			char peer_id[64];
			snprintf(peer_id, sizeof(peer_id), "%llu", incoming_message->peer);

			if (orange_login(self->ctx, username, client_response, client_challenge, peer_id, &result->buf) < 0) {
				ERROR("_orange_rpc_process_requests: Login returned error status code when attempting login!\n");
			}
		}
	} else if (strcmp(rpc_method, "logout") == 0) {
		const char * sid = NULL;

		if (_rpcmsg_parse_logout(params, &sid, &result->buf) == 0) {
			if (orange_logout(self->ctx, sid, &result->buf) != 0) {
				ERROR("_orange_rpc_process_requests: Logout returned error status code when attempting login!\n");
			}
		}
	} else {
		orange_blob_add_jsonrpc_error(&result->buf, JSONRPC_ERROR_METHOD_NOT_FOUND);
	}

	orange_jsonrpc_response_complete(jsonrpc_response);

	*outgoing_response = jsonrpc_response;

	return 0;
}

int orange_rpc_process_requests(struct orange_rpc * self) {
	usleep(1000000000);
	
	return 0;
}

/*
static void * _orange_rpc_worker_thread(void * _self) {
	if (_self == NULL) {
		ERROR("_orange_rpc_worker_thread: Param is null!\n");
		pthread_exit(NULL);
		return NULL;
	}

	struct orange_rpc_worker_thread * worker = (struct orange_rpc_worker_thread *)(_self);
	if (worker == NULL) {
		ERROR("_orange_rpc_worker thread (tid %llu): Worker is null!\n");
		pthread_exit(NULL);
		return NULL;
	}

	struct orange_rpc * self = (struct orange_rpc *)(worker->self);
	if (self == NULL) {
		ERROR("_orange_rpc_worker thread (tid %llu): Self is null!\n");
		pthread_exit(NULL);
		return NULL;
	}

	const uint64_t tid = worker->tid;

	if (tid == 0) {
		while (!self->shutdown) {
			pthread_mutex_lock(&self->peer_list_lock);

			struct timespec ts;
			timespec_from_now_us(&ts, self->timeout_us);

			if (pthread_cond_timedwait(&self->peer_tx_signal, &self->peer_list_lock, &ts) == ETIMEDOUT) {
				pthread_mutex_unlock(&self->peer_list_lock);
				continue;
			}

			struct orange_peer * peer = NULL;
			struct orange_peer * tmp_peer = NULL;

			list_for_each_entry_safe(peer, tmp_peer, &self->peers, list) {
				DEBUG("tid 0 heartbeat 2\n");

				if (peer == NULL) {
					ERROR("_orange_rpc_worker_thread (tid 0): Null peer in list!\n");

					pthread_mutex_lock(&self->lock);
					self->shutdown = 1;
					pthread_mutex_unlock(&self->lock);

					pthread_exit(NULL);
					return NULL;
				}

				struct list_head processed_response_list;
				INIT_LIST_HEAD(&processed_response_list);

				pthread_mutex_lock(&peer->lock);

				if (list_empty(&peer->outgoing_response_list)) {
					continue;
				}

				struct orange_message * batched_message = NULL;

				if (orange_message_new(&batched_message) != 0) {
					ERROR("_orange_rpc_worker_thread (tid 0): Failed to create new batched response message!\n");

					pthread_mutex_unlock(&peer->lock);

					pthread_mutex_lock(&self->lock);
					self->shutdown = 1;
					pthread_mutex_unlock(&self->lock);

					pthread_exit(NULL);
					return NULL;
				}

				const blob_offset_t response_array = blob_open_array(&batched_message->buf);

				while (!list_empty(&peer->outgoing_response_list)) {
					struct orange_jsonrpc_response * outgoing_response = list_first_entry(&peer->outgoing_response_list, struct orange_jsonrpc_response, list);

					if (outgoing_response == NULL) {
						ERROR("_orange_rpc_worker_thread (tid 0): Peer has null outgoing response!\n");

						pthread_mutex_unlock(&peer->lock);

						pthread_mutex_lock(&self->lock);
						self->shutdown = 1;
						pthread_mutex_unlock(&self->lock);

						pthread_exit(NULL);
						return NULL;
					}

					list_del_init(&outgoing_response->list);

					const struct blob_field * response_table = blob_field_first_child(blob_head(&outgoing_response->message->buf));
					blob_put_attr(&batched_message->buf, response_table);

					list_add_tail(&outgoing_response->list, &processed_response_list);
				}

				pthread_mutex_unlock(&peer->lock);

				blob_close_array(&batched_message->buf, response_array);

				if (orange_debug_level >= JUCI_DBG_TRACE){
					DEBUG("sending back: ");
					blob_field_dump_json(blob_field_first_child(blob_head(&batched_message->buf)));
				}

				orange_server_send(self->server, &batched_message);

				if (orange_message_delete(&batched_message) != 0) {
					ERROR("_orange_rpc_worker_thread (tid 0): Failed to delete sent batched response!\n");
				}

				struct orange_jsonrpc_response * sent_response = NULL;
				struct orange_jsonrpc_response * tmp_sent_response = NULL;

				list_for_each_entry_safe(sent_response, tmp_sent_response, &processed_response_list, list) {
					if (sent_response == NULL) {
						ERROR("_orange_rpc_worker_thread (tid 0): Null response in processed list!\n");
						continue;
					}

					if (orange_jsonrpc_response_delete(&sent_response) != 0) {
						ERROR("_orange_rpc_worker_thread (tid 0): Failed to delete sent JSON-RPC response!\n");
					}
				}
			}

			pthread_mutex_unlock(&self->peer_list_lock);

			usleep(1000);
		}

		pthread_exit(NULL);
		return NULL;
	}

	while (!self->shutdown) {
		struct orange_message ** incoming_message_list = calloc(MAX_INCOMING_MESSAGE_BATCH_SIZE, sizeof(struct orange_message *));
		struct orange_jsonrpc_response ** outgoing_response_list = calloc(MAX_INCOMING_MESSAGE_BATCH_SIZE, sizeof(struct orange_jsonrpc_response *));

		if (incoming_message_list == NULL || outgoing_response_list == NULL) {
			ERROR("_orange_rpc_worker thread (tid %llu): Failed to allocate new incoming message list or outgoing response list!\n", tid);
			pthread_exit(NULL);
			return NULL;
		}

		const int64_t received_messages = orange_server_recv(self->server, incoming_message_list, MAX_INCOMING_MESSAGE_BATCH_SIZE, self->timeout_us);

		if (received_messages <= 0) {
			usleep(1000);
			continue;
		}

		DEBUG("_orange_rpc_worker thread (tid %llu): Processing %llu incoming messages...\n", tid, received_messages);

		pthread_mutex_lock(&self->peer_list_lock);

		for (int64_t i = 0; i < received_messages; ++i) {
			DEBUG("tid %llu heartbeat 2\n", tid);

			struct orange_message * incoming_message = incoming_message_list[i];
			if (incoming_message == NULL) {
				ERROR("_orange_rpc_worker thread (tid %llu): Incoming message is null!\n", tid);
				continue;
			}

			struct orange_peer * peer = NULL;
			struct orange_peer * tmp_peer = NULL;

			struct orange_peer * active_peer = NULL;

			list_for_each_entry_safe(peer, tmp_peer, &self->peers, list) {
				if (peer != NULL) {
					if (peer->peer_id == incoming_message->peer) {
						active_peer = peer;
					}
				}
			}

			peer = NULL;
			tmp_peer = NULL;

			if (active_peer == NULL) {
				struct orange_peer * new_peer = calloc(1, sizeof(struct orange_peer));

				if (new_peer == NULL) {
					ERROR("_orange_rpc_worker_thread (tid %llu): Failed to allocate new peer!\n", tid);
					continue;
				}

				new_peer->peer_id = incoming_message->peer;
				pthread_mutex_init(&new_peer->lock, NULL);

				INIT_LIST_HEAD(&new_peer->outgoing_response_list);

				DEBUG("_orange_rpc_worker_thread (tid %llu): Adding peer %08x to peer list\n", tid, new_peer->peer_id);

				DEBUG("here 1\n");
				list_add_tail(&new_peer->list, &self->peers);

				active_peer = new_peer;
			}

			DEBUG("here 2\n");

			struct orange_jsonrpc_response * outgoing_response = NULL;

			//pthread_mutex_lock(&active_peer->lock);

			DEBUG("here 3 %p\n", active_peer);

			pthread_mutex_lock(&self->lock);

			if (_orange_rpc_process_request(self, incoming_message, &outgoing_response) == DEFERRED_STATUS) {
				pthread_mutex_unlock(&self->lock);
				pthread_mutex_unlock(&active_peer->lock);
				continue;
			}

			pthread_mutex_unlock(&self->lock);

			DEBUG("here 4\n");

			list_add_tail(&outgoing_response->list, &active_peer->outgoing_response_list);

			DEBUG("here 5\n");

			//pthread_mutex_unlock(&active_peer->lock);

			pthread_cond_signal(&self->peer_tx_signal);
		}

		pthread_mutex_unlock(&self->peer_list_lock);

		if (incoming_message_list != NULL) {
			free(incoming_message_list);
		}

		usleep(1000);
	}

	pthread_exit(NULL);
	return NULL;
}*/

static int _orange_rpc_serve_client_callback(void * _self, struct orange_srv_ws_client * client, struct orange_message * incoming_message) {
	if (_self == NULL || client == NULL) {
		ERROR("_orange_rpc_serve_client_callback: Param is null!\n");
		return -1;
	}

	TRACE("_orange_rpc_serve_client_callback: Processing message from client: %llu\n", client->peer_id);

	if (incoming_message->buf.buf == NULL) {
		ERROR("_orange_rpc_serve_client_callback: Incoming websocket message has null blob buffer!\n");
		return -1;
	}

	struct orange_rpc * self = (struct orange_rpc *)(_self);

	struct orange_jsonrpc_response * outgoing_response = NULL;

	pthread_mutex_lock(&self->lock);

	const int status_code = _orange_rpc_process_request(self, incoming_message, &outgoing_response);

	pthread_mutex_unlock(&self->lock);

	if (orange_message_delete(&incoming_message) != 0) {
		ERROR("_orange_rpc_worker_thread: Failed to delete incoming response message!\n");
	}

	if (status_code == 0) {
		if (outgoing_response == NULL) {
			ERROR("_orange_rpc_worker_thread: Outgoing response is null!\n");
			return -1;
		}

		pthread_mutex_unlock(&client->lock);

		if (orange_server_send(self->server, &outgoing_response->message) != 0) {
			ERROR("_orange_rpc_worker_thread: Failed to send response!\n");

			pthread_mutex_lock(&client->lock);

			if (orange_jsonrpc_response_delete(&outgoing_response) != 0) {
				ERROR("_orange_rpc_worker_thread: Failed to delete sent outgoing message!\n");
			}

			return -1;
		}

		pthread_mutex_lock(&client->lock);

		if (orange_debug_level >= JUCI_DBG_TRACE){
			DEBUG("sending back: ");
			blob_field_dump_json(blob_field_first_child(blob_head(&outgoing_response->message->buf)));
		}

		if (orange_jsonrpc_response_delete(&outgoing_response) != 0) {
			ERROR("_orange_rpc_worker_thread: Failed to delete sent outgoing message!\n");
		}
	}

	return 0;
}

static void * _orange_rpc_worker_thread(void * _self) {
	if (_self == NULL) {
		ERROR("orange_rpc_process_requests: Self is null!\n");
		pthread_exit(NULL);
		return NULL;
	}

	struct orange_rpc * self = (struct orange_rpc *)(_self);
	if (self == NULL) {
		ERROR("orange_rpc_process_requests: Self is null!\n");
		pthread_exit(NULL);
		return NULL;
	}

	while (!self->shutdown) {
		const int64_t received_messages = orange_server_recv(self->server, self->timeout_us, self, _orange_rpc_serve_client_callback);
		if (received_messages > 0) {
			DEBUG("_orange_rpc_worker_thread: Processed %lli messages\n", received_messages);
		}
	}

	pthread_exit(NULL);
	return NULL;
}

void orange_rpc_init(struct orange_rpc * self, orange_server_t server, struct orange * ctx, unsigned long long timeout_us, unsigned int num_workers) {
	if (self == NULL) {
		ERROR("orange_rpc_init: Self is null!\n");
		return;
	}

	if (ctx == NULL) {
		ERROR("orange_rpc_init: Context is null!\n");
		return;
	}

	self->server = server; 
	self->ctx = ctx; 
	self->timeout_us = timeout_us; 
	self->shutdown = 0;

	INIT_LIST_HEAD(&self->peers);
	INIT_LIST_HEAD(&self->worker_thread_list);

	pthread_mutex_init(&self->lock, NULL);
	pthread_mutex_init(&self->peer_list_lock, NULL);

	pthread_cond_init(&self->peer_tx_signal, NULL);

	if (orange_init_lua_worker(self->ctx, server) != 0) {
		ERROR("orange_rpc_init: Failed to initialize lua worker!\n");
	}

	pthread_t pthread;

	pthread_create(&pthread, NULL, _orange_rpc_worker_thread, self);

	//for (size_t i = 0; i < ORANGE_RPC_THREAD_COUNT; ++i) {
	//	//struct orange_rpc_worker_thread * worker = calloc(1, sizeof(struct orange_rpc_worker_thread));
	//	//if (worker == NULL) {
	//	//	ERROR("orange_rpc_init: Failed to allocate new worker thread!\n");
	//	//	self->shutdown = 1;
	//	//	return;
	//	//}
//
	//	//worker->tid = i;
	//	//worker->self = self;
//
	//	//worker->thread = pthread;
//
	//	//list_add_tail(&worker->list, &self->worker_thread_list);
	//}

	LOG("orange_rpc_init: Initialized RPC server state.\n");
}

void orange_rpc_deinit(struct orange_rpc *self){
	pthread_mutex_lock(&self->lock); 
	self->shutdown = 1; 
	pthread_mutex_unlock(&self->lock);
	pthread_mutex_destroy(&self->lock);
}

void orange_rpc_broadcast_event(struct orange_rpc *self, const char *name, const struct blob_field *data){
	pthread_mutex_lock(&self->lock); 
	// send broadcast message

	struct orange_message * result = NULL;

	if (orange_message_new(&result) != 0) {
		ERROR("orange_rpc_broadcast_event: Failed to create new broadcast message!\n");

		pthread_mutex_unlock(&self->lock);

		return;
	}

	result->peer = 0; 

	blob_offset_t t = blob_open_table(&result->buf); 
	blob_put_string(&result->buf, "jsonrpc"); 
	blob_put_string(&result->buf, "2.0"); 
	blob_put_string(&result->buf, "method"); 
	blob_put_string(&result->buf, name); 
	blob_put_string(&result->buf, "params"); 
	blob_put_attr(&result->buf, data); 
	blob_close_table(&result->buf, t); 

	orange_server_send(self->server, &result); 

	pthread_mutex_unlock(&self->lock); 
}

//bool orange_rpc_running(struct orange_rpc *self){
	//return self->num_workers > 0; 
//}
