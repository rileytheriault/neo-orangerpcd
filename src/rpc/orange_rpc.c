/** :ms-top-comment
*
* REWRITTEN BY: Riley J. Theriault (she/her)
* EMAIL: rileyjtheriault@gmail.com
*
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
**/

#include "orange_rpc.h"

#include <unistd.h>
#include <pthread.h>

#include "orange.h"
#include "json_rpc.h"
#include "../utils/internal.h"
#include "../utils/md5.h"
#include "../utils/sha256.h"
#include "../websocket/orange_ws_server.h"

static int _rpcmsg_parse_message(const struct orange_blob * message, uint32_t * request_id, const char ** method_name, const struct orange_blob_field ** params, struct orange_blob * response_buffer) {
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

	struct orange_blob_policy policy[] = {
		{ .name = "jsonrpc", .type = BLOB_FIELD_STRING, .value = NULL },
		{ .name = "id", .type = BLOB_FIELD_INT32, .value = NULL },
		{ .name = "method", .type = BLOB_FIELD_STRING, .value = NULL },
		{ .name = "params", .type = BLOB_FIELD_ARRAY, .value = NULL }
	};

	const struct orange_blob_field * blob = orange_blob_field_first_child(orange_blob_head(message));

	if (orange_blob_field_parse_table_values(blob, policy, 4) != 0) {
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

	const char * client_jsonrpc_version = orange_blob_field_get_string(policy[0].value);
	if (client_jsonrpc_version == NULL) {
		ERROR("_rpcmsg_parse_message: JSON-RPC version missing from incoming JSON-RPC message!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_REQUEST);

		return -1;
	}

	if (strcmp(client_jsonrpc_version, SERVER_JSONRPC_VERSION) != 0) {
		ERROR("_rpcmsg_parse_message: Client JSON-RPC version incompatable with server JSON-RPC version %s!\n", SERVER_JSONRPC_VERSION);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_REQUEST);

		return -1;
	}

	*request_id = orange_blob_field_get_int(policy[1].value);
	*method_name = orange_blob_field_get_string(policy[2].value);
	*params = policy[3].value;

	if (*method_name == NULL || *params == NULL) {
		ERROR("_rpcmsg_parse_message: Failed to parse incoming JSON-RPC message!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_REQUEST);

		return -1;
	}

	return 0;
}

static int _rpcmsg_parse_call(const struct orange_blob_field * params, const char ** sid, const char ** object, const char ** method, const struct orange_blob_field ** args, struct orange_blob * response_buffer) {
	if (response_buffer == NULL) {
		ERROR("_rpcmsg_parse_call: Response buffer is null!\n");
		return -1;
	}

	if (params == NULL || sid == NULL || object == NULL || method == NULL) {
		ERROR("_rpcmsg_parse_call: Param was null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	struct orange_blob_policy policy[] = {
		{ .type = BLOB_FIELD_STRING, .value = NULL }, // sid
		{ .type = BLOB_FIELD_STRING, .value = NULL }, // object
		{ .type = BLOB_FIELD_STRING, .value = NULL }, // method
		{ .type = BLOB_FIELD_TABLE, .value = NULL } // args
	};

	if (orange_blob_field_parse_array_values(params, policy, 4, true) != 0) {
		ERROR("_rpcmsg_parse_call: Failed to parse incoming JSON-RPC call request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	if (policy[0].value == NULL || policy[1].value == NULL || policy[2].value == NULL || policy[3].value == NULL) {
		ERROR("_rpcmsg_parse_call: Failed to parse incoming JSON-RPC call request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	*sid = orange_blob_field_get_string(policy[0].value);
	*object = orange_blob_field_get_string(policy[1].value);
	*method = orange_blob_field_get_string(policy[2].value);
	*args = policy[3].value;

	if (*sid == NULL || *object == NULL || *method == NULL) {
		ERROR("_rpcmsg_parse_call: Failed to parse incoming JSON-RPC call request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	return 0;
}

static int _rpcmsg_parse_list(const struct orange_blob_field * params, const char ** sid, const char ** path, struct orange_blob * response_buffer) {
	if (response_buffer == NULL) {
		ERROR("_rpcmsg_parse_list: Response buffer is null!\n");
		return -1;
	}

	if (params == NULL || sid == NULL || path == NULL) {
		ERROR("_rpcmsg_parse_list: Param is null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	struct orange_blob_policy policy[] = {
		{ .type = BLOB_FIELD_STRING, .value = NULL }, // sid
		{ .type = BLOB_FIELD_STRING, .value = NULL } // path
	};

	if (orange_blob_field_parse_array_values(params, policy, 2, true) != 0) {
		ERROR("_rpcmsg_parse_list: Failed to parse incoming JSON-RPC list request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	if (policy[0].value == NULL || policy[1].value == NULL) {
		ERROR("_rpcmsg_parse_list: Failed to parse incoming JSON-RPC list request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	*sid = orange_blob_field_get_string(policy[0].value);
	*path = orange_blob_field_get_string(policy[1].value);

	if (*sid == NULL || *path == NULL) {
		ERROR("_rpcmsg_parse_list: Failed to parse incoming JSON-RPC list request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	return 0;
}

static int _rpcmsg_parse_challenge(const struct orange_blob_field * params, const char ** username, struct orange_blob * response_buffer) {
	if (response_buffer == NULL) {
		ERROR("_rpcmsg_parse_challenge: Response buffer is null!\n");
		return -1;
	}

	if (params == NULL || username == NULL) {
		ERROR("_rpcmsg_parse_challenge: Param is null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	struct orange_blob_policy policy[] = {
		{ .type = BLOB_FIELD_STRING, .value = NULL } // username
	};

	if (orange_blob_field_parse_array_values(params, policy, 1, true) != 0) {
		ERROR("_rpcmsg_parse_challenge: Failed to parse incoming JSON-RPC challenge request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	if (policy[0].value == NULL) {
		ERROR("_rpcmsg_parse_challenge: Failed to parse incoming JSON-RPC challenge request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	*username = orange_blob_field_get_string(policy[0].value);

	if (*username == NULL) {
		ERROR("_rpcmsg_parse_challenge: Failed to parse incoming JSON-RPC challenge request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	return 0;
}

static int _rpcmsg_parse_login(const struct orange_blob_field * params, const char ** username, const char ** client_response,
	const char ** client_challenge, const char ** totp_response, struct orange_blob * response_buffer) {

	if (response_buffer == NULL) {
		ERROR("_rpcmsg_parse_login: Response buffer is null!\n");
		return -1;
	}

	if (params == NULL || username == NULL || client_response == NULL || client_challenge == NULL) {
		ERROR("_rpcmsg_parse_login: Param is null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	struct orange_blob_policy policy[] = {
		{ .type = BLOB_FIELD_STRING, .value = NULL }, // username
		{ .type = BLOB_FIELD_STRING, .value = NULL }, // challenge response
		{ .type = BLOB_FIELD_STRING, .value = NULL }, // client challenge
		{ .type = BLOB_FIELD_STRING, .value = NULL } // totp response
	};

	if (orange_blob_field_parse_array_values(params, policy, 4, false) != 0) {
		ERROR("_rpcmsg_parse_login: Failed to parse incoming JSON-RPC login request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	if (policy[0].value == NULL || policy[1].value == NULL || policy[2].value == NULL) {
		ERROR("_rpcmsg_parse_login: Failed to parse incoming JSON-RPC login request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	*username = orange_blob_field_get_string(policy[0].value);
	*client_response = orange_blob_field_get_string(policy[1].value);
	*client_challenge = orange_blob_field_get_string(policy[2].value);

	if (*username == NULL || *client_response == NULL || *client_challenge == NULL) {
		ERROR("_rpcmsg_parse_login: Failed to parse incoming JSON-RPC login request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	const size_t response_length = strlen(*client_response);
	const size_t challenge_length = strlen(*client_challenge);

#if ORANGE_ALLOW_MD5_AUTHENTICATION
	if (response_length != MD5_HASH_SIZE * 2 && response_length != SHA256_HASH_SIZE * 2) {
#else
	if (response_length != SHA256_HASH_SIZE * 2) {
#endif

		ERROR("_rpcmsg_parse_login: Invalid login challenge response length!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	if (challenge_length < ORANGE_MIN_CLIENT_CHALLENGE_LENGTH || challenge_length > ORANGE_MAX_CLIENT_CHALLENGE_LENGTH) {
		ERROR("_rpcmsg_parse_login: Invalid client challenge length: %zu!\n", challenge_length);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	if (policy[3].value != NULL) {
		*totp_response = orange_blob_field_get_string(policy[3].value);
		if (*totp_response == NULL || strlen(*totp_response) != SHA256_HASH_SIZE * 2) {
			ERROR("_rpcmsg_parse_login: Invalid TOTP response!\n");

			orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

			return -1;
		}
	}

	return 0;
}

static int _rpcmsg_parse_logout(const struct orange_blob_field * params, const char ** sid, struct orange_blob * response_buffer) {
	if (response_buffer == NULL) {
		ERROR("_rpcmsg_parse_logout: Response buffer is null!\n");
		return -1;
	}

	if (params == NULL || sid == NULL) {
		ERROR("_rpcmsg_parse_logout: Param was null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	struct orange_blob_policy policy[] = {
		{ .type = BLOB_FIELD_STRING, .value = NULL }, // sid
	};

	if (orange_blob_field_parse_array_values(params, policy, 1, true) != 0) {
		ERROR("_rpcmsg_parse_logout: Failed to parse incoming JSON-RPC logout request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	if (policy[0].value == NULL) {
		ERROR("_rpcmsg_parse_logout: Failed to parse incoming JSON-RPC logout request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	*sid = orange_blob_field_get_string(policy[0].value);

	if (*sid == NULL) {
		ERROR("_rpcmsg_parse_logout: Failed to parse incoming JSON-RPC logout request!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	return 0;
}

#define DEFERRED_STATUS -2000

static int _orange_rpc_process_request(const struct orange_rpc * self, const struct orange_message * incoming_message, struct orange_jsonrpc_response ** outgoing_response) {
	struct timespec tss, tse;

	if (self == NULL) {
		ERROR("_orange_rpc_process_request: Self is null!\n");
		return -1;
	}

	if (incoming_message == NULL || outgoing_response == NULL) {
		ERROR("_orange_rpc_process_request: Param is null!\n");
		return -1;
	}

	if (incoming_message->buf.buf == NULL) {
		return -1;
	}

	if(orange_debug_level >= ORANGE_DBG_DEBUG){
		DEBUG("_orange_rpc_process_request: Got message from %llu: ", incoming_message->peer);
		orange_blob_dump_json(&incoming_message->buf);
	}

	struct orange_jsonrpc_response * jsonrpc_response = NULL;

	if (orange_jsonrpc_response_new(&jsonrpc_response) != 0) {
		ERROR("_orange_rpc_process_request: Failed to create new JSON-RPC response!\n");
		return -1;
	}

	struct orange_message * result = jsonrpc_response->message;

	if (result == NULL) {
		ERROR("_orange_rpc_process_request: Failed to create new JSON-RPC response message!\n");
		return -1;
	}

	if (orange_jsonrpc_response_initialize(jsonrpc_response, incoming_message->peer) != 0) {
		ERROR("_orange_rpc_process_request: Failed to initialize JSON-RPC response!\n");

		orange_jsonrpc_response_delete(&jsonrpc_response);

		return -1;
	}

	uint32_t request_id = 0;
	const char * rpc_method = NULL;
	const struct orange_blob_field * params = NULL;

	if (_rpcmsg_parse_message(&incoming_message->buf, &request_id, &rpc_method, (const struct orange_blob_field **)(&params), &result->buf) != 0) {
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
		const struct orange_blob_field * request_arguments_list = NULL;

		if (_rpcmsg_parse_call(params, &sid, &object, &method, &request_arguments_list, &result->buf) == 0) {
			if (orange_call(self->ctx, sid, object, method, request_arguments_list, jsonrpc_response) == 1) {
				return DEFERRED_STATUS; // lua worker thread frees jsonrpc response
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
			char * ip_address = NULL;
			if (orange_server_get_client_ip(self->server, incoming_message->peer, &ip_address) != 0) {
				ERROR("_orange_rpc_process_request (challenge): Failed to get client ip address!\n");

				orange_blob_add_jsonrpc_error(&result->buf, JSONRPC_ERROR_INTERNAL_ERROR);
			} else {
				LOG("_orange_rpc_process_request (challenge): Received login challenge & salt request for user %s from ip: %s\n", username, ip_address);
				free(ip_address);

				char salt[32];
				enum orange_shadow_hash_type hash_type = 0;

				if (orange_get_salt(self->ctx, username, salt, sizeof(salt), &hash_type) == 0) {
					struct orange_challenge * challenge = NULL;

					if (orange_create_challenge(self->ctx, username, incoming_message->peer, &challenge) == 0) {
						orange_blob_put_string(&result->buf, "result");
						const orange_blob_offset_t challenge_result_table = orange_blob_open_table(&result->buf);

						orange_blob_put_string(&result->buf, "token");
						orange_blob_put_string(&result->buf, challenge->server_challenge);

						orange_blob_put_string(&result->buf, "salt");
						orange_blob_put_string(&result->buf, salt);

						orange_blob_put_string(&result->buf, "hash_type");

						if (hash_type == ORANGE_SHADOW_HASH_TYPE_MD5CRYPT) {
							orange_blob_put_string(&result->buf, "md5crypt");
						} else if (hash_type == ORANGE_SHADOW_HASH_TYPE_SHA512CRYPT) {
							orange_blob_put_string(&result->buf, "sha512crypt");
						} else {
							orange_blob_put_string(&result->buf, "unknown");
						}

						orange_blob_close_table(&result->buf, challenge_result_table);

						jsonrpc_response->flags |= JSONRPC_RESPONSE_FLAGS_SENSITIVE;
					} else {
						ERROR("_orange_rpc_process_request (challenge): Failed to create challenge for user %s!\n", username);

						orange_blob_add_jsonrpc_error(&result->buf, JSONRPC_ERROR_INTERNAL_ERROR);
					}
				} else {
					orange_blob_add_jsonrpc_error(&result->buf, JSONRPC_ERROR_INVALID_PARAMS);
				}
			}
		}

		sha256_explicit_bzero(incoming_message->buf.buf, incoming_message->buf.memlen);
	} else if (strcmp(rpc_method, "login") == 0) {
		const char * username = NULL;
		const char * client_response = NULL;
		const char * client_challenge = NULL;
		const char * totp_response = NULL;

		if (_rpcmsg_parse_login(params, &username, &client_response, &client_challenge, &totp_response, &result->buf) == 0) {
			char * ip_address = NULL;
			if (orange_server_get_client_ip(self->server, incoming_message->peer, &ip_address) != 0) {
				ERROR("_orange_rpc_process_request (login): Failed to get client ip address!\n");

				orange_blob_add_jsonrpc_error(&result->buf, JSONRPC_ERROR_INTERNAL_ERROR);
			} else {
				LOG("_orange_rpc_process_request (login): Login attempt for user %s received from ip: %s\n", username, ip_address);
				free(ip_address);

				if (orange_login(self->ctx, username, client_response, client_challenge, totp_response, incoming_message->peer, &result->buf) < 0) {
					ERROR("_orange_rpc_process_request (login): Login returned error status code when attempting login!\n");
				}

				jsonrpc_response->flags |= JSONRPC_RESPONSE_FLAGS_SENSITIVE;
			}
		}

		sha256_explicit_bzero(incoming_message->buf.buf, incoming_message->buf.memlen);
	} else if (strcmp(rpc_method, "logout") == 0) {
		const char * sid = NULL;

		if (_rpcmsg_parse_logout(params, &sid, &result->buf) == 0) {
			if (orange_logout(self->ctx, sid, &result->buf) != 0) {
				ERROR("_orange_rpc_process_request (logout): Logout returned error status code!\n");
			}
		}
	} else {
		orange_blob_add_jsonrpc_error(&result->buf, JSONRPC_ERROR_METHOD_NOT_FOUND);
	}

	orange_jsonrpc_response_complete(jsonrpc_response);

	*outgoing_response = jsonrpc_response;

	return 0;
}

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

	const struct orange_rpc * self = (struct orange_rpc *)(_self);

	struct orange_jsonrpc_response * outgoing_response = NULL;

	const int status_code = _orange_rpc_process_request(self, incoming_message, &outgoing_response);

	if (orange_message_delete(&incoming_message) != 0) {
		ERROR("_orange_rpc_serve_client_callback: Failed to delete incoming message!\n");
	}

	if (status_code == 0) {
		if (outgoing_response == NULL) {
			ERROR("_orange_rpc_worker_thread: Outgoing response is null!\n");
			return -1;
		}

		pthread_mutex_unlock(&client->lock);

		if (orange_server_send(self->server, outgoing_response) != 0) {
			ERROR("_orange_rpc_serve_client_callback: Failed to send response!\n");

			pthread_mutex_lock(&client->lock);

			if (outgoing_response->flags & JSONRPC_RESPONSE_FLAGS_SENSITIVE) {
				sha256_explicit_bzero(outgoing_response->message->buf.buf, outgoing_response->message->buf.memlen);
			}

			if (orange_jsonrpc_response_delete(&outgoing_response) != 0) {
				ERROR("_orange_rpc_serve_client_callback: Failed to delete sent outgoing message!\n");
			}

			return -1;
		}

		pthread_mutex_lock(&client->lock);

		if (orange_debug_level >= ORANGE_DBG_TRACE){
			TRACE("_orange_rpc_serve_client_callback: Sending back: ");
			orange_blob_field_dump_json(orange_blob_field_first_child(orange_blob_head(&outgoing_response->message->buf)));
		}

		if (outgoing_response->flags & JSONRPC_RESPONSE_FLAGS_SENSITIVE) {
			sha256_explicit_bzero(outgoing_response->message->buf.buf, outgoing_response->message->buf.memlen);
		}

		if (orange_jsonrpc_response_delete(&outgoing_response) != 0) {
			ERROR("_orange_rpc_serve_client_callback: Failed to delete sent outgoing message!\n");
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

	pthread_mutex_lock(&self->lock);
	while (!self->shutdown) {
		pthread_mutex_unlock(&self->lock);

		const int64_t received_messages = orange_server_recv(self->server, self->timeout_us, self, _orange_rpc_serve_client_callback);
		if (received_messages > 0) {
			DEBUG("_orange_rpc_worker_thread: Processed %lli messages\n", received_messages);
		}

		pthread_mutex_lock(&self->lock);
	}
	pthread_mutex_unlock(&self->lock);

	pthread_exit(NULL);
	return NULL;
}

int orange_rpc_new(struct orange_rpc ** out, orange_server_t server, struct orange * ctx, const uint64_t timeout_us) {
	if (out == NULL) {
		ERROR("orange_rpc_init: Self is null!\n");
		return -1;
	}

	if (ctx == NULL) {
		ERROR("orange_rpc_init: Context is null!\n");
		return -1;
	}

	struct orange_rpc * self = calloc(1, sizeof(struct orange_rpc));
	if (self == NULL) {
		ERROR("orange_rpc_new: Failed to allocate new RPC context!\n");
		return -1;
	}

	self->server = server; 
	self->ctx = ctx; 
	self->timeout_us = timeout_us; 
	self->shutdown = 0;

	pthread_mutex_init(&self->lock, NULL);

	if (orange_init_lua_worker(self->ctx, server) != 0) {
		ERROR("orange_rpc_init: Failed to initialize lua worker!\n");
		return -1;
	}

	pthread_t pthread;

	pthread_create(&pthread, NULL, _orange_rpc_worker_thread, self);

	*out = self;

	LOG("orange_rpc_init: Initialized RPC server state.\n");

	return 0;
}

void orange_rpc_delete(struct orange_rpc ** _self) {
	if (_self == NULL || *_self == NULL) {
		ERROR("_orange_rpc_delete: Self is null!\n");
		return;
	}

	struct orange_rpc * self = *_self;

	pthread_mutex_lock(&self->lock);
	self->shutdown = 1;
	pthread_mutex_unlock(&self->lock);

	pthread_mutex_destroy(&self->lock);

	free(self);
	*_self = NULL;
}
