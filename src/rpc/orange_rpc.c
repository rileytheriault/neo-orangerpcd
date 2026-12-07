/** :ms-top-comment
*
* REWRITTEN BY: Riley J. Theriault (she/her) 2026
* EMAIL: rileyjtheriault@gmail.com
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
#include <sys/prctl.h>

#include "config.h"

#include "orange.h"
#include "json_rpc.h"

#include "utils/internal.h"
#include "utils/crypto/md5.h"
#include "utils/crypto/sha256.h"

#include "websocket/orange_ws_server.h"

#include "blobpack/orange_blob_policy.h"
#include "blobpack/orange_blob_json_enc.h"

static int _rpcmsg_parse_message(const struct orange_blob * message, uint32_t * request_id, const char ** method_name, const struct orange_blob_field ** params, struct orange_blob * response_buffer) {
	if (message == NULL) {
		ERROR("Incoming message is null!\n");
		return -1;
	}

	if (response_buffer == NULL) {
		ERROR("Response buffer is null!\n");
		return -1;
	}

	if (request_id == NULL || method_name == NULL || params == NULL) {
		ERROR("Param was null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	struct orange_blob_policy policy[] = {
		{ .name = "jsonrpc", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true },
		{ .name = "id", .type = ORANGE_BLOB_FIELD_INT32, .value = NULL, .required = true },
		{ .name = "method", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true },
		{ .name = "params", .type = ORANGE_BLOB_FIELD_ARRAY, .value = NULL, .required = true }
	};

	const struct orange_blob_field * blob = orange_blob_field_first_child(orange_blob_head(message));

	if (orange_blob_field_parse_table_values(blob, policy, 4) != 0) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_REQUEST);

		return -1;
	}

	if (policy[0].value == NULL || policy[1].value == NULL || policy[2].value == NULL || policy[3].value == NULL) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_REQUEST);

		return -1;
	}

	const char * client_jsonrpc_version = orange_blob_field_get_string(policy[0].value);
	if (client_jsonrpc_version == NULL) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_REQUEST);

		return -1;
	}

	if (strcmp(client_jsonrpc_version, SERVER_JSONRPC_VERSION) != 0) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_REQUEST);

		return -1;
	}

	*request_id = orange_blob_field_get_i32(policy[1].value);
	*method_name = orange_blob_field_get_string(policy[2].value);
	*params = policy[3].value;

	if (*method_name == NULL || *params == NULL) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_REQUEST);

		return -1;
	}

	return 0;
}

static int _rpcmsg_parse_call(const struct orange_blob_field * params, const char ** sid, const char ** object, const char ** method, const struct orange_blob_field ** args, struct orange_blob * response_buffer) {
	if (response_buffer == NULL) {
		ERROR("Response buffer is null!\n");
		return -1;
	}

	if (params == NULL || sid == NULL || object == NULL || method == NULL) {
		ERROR("Param was null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	struct orange_blob_policy policy[] = {
		{ .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }, // sid
		{ .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }, // object
		{ .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }, // method
		{ .type = ORANGE_BLOB_FIELD_TABLE, .value = NULL, .required = true } // args
	};

	if (orange_blob_field_parse_array_values(params, policy, 4) != 0) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	if (policy[0].value == NULL || policy[1].value == NULL || policy[2].value == NULL || policy[3].value == NULL) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	*sid = orange_blob_field_get_string(policy[0].value);
	*object = orange_blob_field_get_string(policy[1].value);
	*method = orange_blob_field_get_string(policy[2].value);
	*args = policy[3].value;

	if (*sid == NULL || *object == NULL || *method == NULL) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	return 0;
}

static int _rpcmsg_parse_list(const struct orange_blob_field * params, const char ** sid, const char ** path, struct orange_blob * response_buffer) {
	if (response_buffer == NULL) {
		ERROR("Response buffer is null!\n");
		return -1;
	}

	if (params == NULL || sid == NULL || path == NULL) {
		ERROR("Param is null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	struct orange_blob_policy policy[] = {
		{ .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }, // sid
		{ .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true } // path
	};

	if (orange_blob_field_parse_array_values(params, policy, 2) != 0) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	if (policy[0].value == NULL || policy[1].value == NULL) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	*sid = orange_blob_field_get_string(policy[0].value);
	*path = orange_blob_field_get_string(policy[1].value);

	if (*sid == NULL || *path == NULL) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	return 0;
}

static int _rpcmsg_parse_challenge(const struct orange_blob_field * params, const char ** username, struct orange_blob * response_buffer) {
	if (response_buffer == NULL) {
		ERROR("Response buffer is null!\n");
		return -1;
	}

	if (params == NULL || username == NULL) {
		ERROR("Param is null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	struct orange_blob_policy policy[] = {
		{ .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true } // username
	};

	if (orange_blob_field_parse_array_values(params, policy, 1) != 0) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	if (policy[0].value == NULL) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	*username = orange_blob_field_get_string(policy[0].value);

	if (*username == NULL) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	if (strlen(*username) > ORANGE_MAX_USERNAME_LENGTH) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	return 0;
}

static int _rpcmsg_parse_login(const struct orange_blob_field * params, const char ** username, const char ** client_response,
	const char ** client_challenge, const char ** totp_response, struct orange_blob * response_buffer) {

	if (response_buffer == NULL) {
		ERROR("Response buffer is null!\n");
		return -1;
	}

	if (params == NULL || username == NULL || client_response == NULL || client_challenge == NULL) {
		ERROR("Param is null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	struct orange_blob_policy policy[] = {
		{ .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }, // username
		{ .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }, // challenge response
		{ .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }, // client challenge
		{ .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = false } // totp response
	};

	if (orange_blob_field_parse_array_values(params, policy, 4) != 0) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	if (policy[0].value == NULL || policy[1].value == NULL || policy[2].value == NULL) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	*username = orange_blob_field_get_string(policy[0].value);
	*client_response = orange_blob_field_get_string(policy[1].value);
	*client_challenge = orange_blob_field_get_string(policy[2].value);

	if (*username == NULL || *client_response == NULL || *client_challenge == NULL) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	if (strlen(*username) > ORANGE_MAX_USERNAME_LENGTH) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	const size_t username_length = strlen(*username);
	const size_t response_length = strlen(*client_response);
	const size_t challenge_length = strlen(*client_challenge);

	if (username_length < ORANGE_MIN_USERNAME_LENGTH || username_length > ORANGE_MAX_USERNAME_LENGTH) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

#if ORANGE_ALLOW_MD5_AUTHENTICATION
	if (response_length != MD5_HASH_SIZE * 2 && response_length != SHA256_HASH_SIZE * 2) {
#else
	if (response_length != SHA256_HASH_SIZE * 2) {
#endif

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	if (challenge_length < ORANGE_MIN_CLIENT_CHALLENGE_LENGTH || challenge_length > ORANGE_MAX_CLIENT_CHALLENGE_LENGTH) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	if (policy[3].value != NULL) {
		*totp_response = orange_blob_field_get_string(policy[3].value);
		if (*totp_response == NULL || strlen(*totp_response) != SHA256_HASH_SIZE * 2) {
			orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

			return -1;
		}
	}

	return 0;
}

static int _rpcmsg_parse_logout(const struct orange_blob_field * params, const char ** sid, struct orange_blob * response_buffer) {
	if (response_buffer == NULL) {
		ERROR("Response buffer is null!\n");
		return -1;
	}

	if (params == NULL || sid == NULL) {
		ERROR("Param was null!\n");

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;
	}

	struct orange_blob_policy policy[] = {
		{ .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }, // sid
	};

	if (orange_blob_field_parse_array_values(params, policy, 1) != 0) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	if (policy[0].value == NULL) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	*sid = orange_blob_field_get_string(policy[0].value);

	if (*sid == NULL) {
		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INVALID_PARAMS);

		return -1;
	}

	return 0;
}

static int _orange_rpc_process_request(const struct orange_rpc * self, const struct orange_message * incoming_message,
	struct orange_jsonrpc_response ** outgoing_response, struct orange_srv_ws_client * client) {
	struct timespec tss, tse;

	if (self == NULL || incoming_message == NULL || outgoing_response == NULL || client == NULL) {
		ERROR("Param is null!\n");
		return -1;
	}

	if (orange_debug_level >= ORANGE_DBG_TRACE) {
		char * json = NULL;
		size_t json_length = 0;
		if (orange_blob_field_to_json(orange_blob_field_first_child(orange_blob_head(&incoming_message->buf)), incoming_message->buf.buf_size, &json, &json_length) == 0) {
			TRACE("Got message from %llu: %s\n", incoming_message->peer, json);
			free(json);
		}
	}

	struct orange_jsonrpc_response * jsonrpc_response = NULL;

	if (orange_jsonrpc_response_new(&jsonrpc_response) != 0) {
		ERROR("Failed to create new JSON-RPC response!\n");
		return -1;
	}

	struct orange_message * result = jsonrpc_response->message;

	if (result == NULL) {
		ERROR("Failed to create new JSON-RPC response message!\n");
		return -1;
	}

	if (orange_jsonrpc_response_initialize(jsonrpc_response, incoming_message->peer) != 0) {
		ERROR("Failed to initialize JSON-RPC response!\n");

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
				return 1; // lua worker thread is given ownership of jsonrpc_response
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

			pthread_mutex_lock(&client->lock);
			LOG("Received login challenge & salt request from ip: %s\n", client->ip_address);
			pthread_mutex_unlock(&client->lock);

			orange_challenge(self->ctx, username, incoming_message->peer, &result->buf);

			jsonrpc_response->flags |= JSONRPC_RESPONSE_FLAGS_SENSITIVE;
		}

		sha256_explicit_bzero(incoming_message->buf.buffer, incoming_message->buf.buf_size);
	} else if (strcmp(rpc_method, "login") == 0) {
		const char * username = NULL;
		const char * client_response = NULL;
		const char * client_challenge = NULL;
		const char * totp_response = NULL;

		if (_rpcmsg_parse_login(params, &username, &client_response, &client_challenge, &totp_response, &result->buf) == 0) {
			pthread_mutex_lock(&client->lock);
			LOG("Received login request from ip: %s\n", client->ip_address);
			pthread_mutex_unlock(&client->lock);

			if (orange_login(self->ctx, username, client_response, client_challenge, totp_response, incoming_message->peer, &result->buf) < 0) {
				ERROR("Login returned error status code when attempting login!\n");
			}

			jsonrpc_response->flags |= JSONRPC_RESPONSE_FLAGS_SENSITIVE;
		}

		sha256_explicit_bzero(incoming_message->buf.buffer, incoming_message->buf.buf_size);
	} else if (strcmp(rpc_method, "logout") == 0) {
		const char * sid = NULL;

		if (_rpcmsg_parse_logout(params, &sid, &result->buf) == 0) {
			if (orange_logout(self->ctx, sid, &result->buf) != 0) {
				ERROR("Logout returned error status code!\n");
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
	if (_self == NULL || client == NULL || incoming_message == NULL) {
		ERROR("Param is null!\n");
		return -1;
	}

	TRACE("Processing message from client: %llu\n", incoming_message->peer);

	if (incoming_message->buf.buffer == NULL) {
		ERROR("Incoming websocket message has null blob buffer!\n");
		return -1;
	}

	const struct orange_rpc * self = (struct orange_rpc *)(_self);

	struct orange_jsonrpc_response * outgoing_response = NULL;

	const int status_code = _orange_rpc_process_request(self, incoming_message, &outgoing_response, client);

	if (orange_message_delete(&incoming_message) != 0) {
		ERROR("Failed to delete incoming message!\n");
	}

	if (status_code == 0) {
		if (outgoing_response == NULL) {
			ERROR("Outgoing response is null!\n");
			return -1;
		}

		if (orange_debug_level >= ORANGE_DBG_TRACE) {
			char * json = NULL;
			size_t json_length = 0;
			if (orange_blob_field_to_json(orange_blob_field_first_child(orange_blob_head(&outgoing_response->message->buf)), outgoing_response->message->buf.buf_size, &json, &json_length) == 0) {
				TRACE("Sending back: %s\n", json);
				free(json);
			}
		}

		if (orange_server_send_to(self->server, outgoing_response, client) != 0) {
			ERROR("Failed to send response!\n");

			if (outgoing_response->flags & JSONRPC_RESPONSE_FLAGS_SENSITIVE) {
				sha256_explicit_bzero(outgoing_response->message->buf.buffer, outgoing_response->message->buf.buf_size);
			}

			if (orange_jsonrpc_response_delete(&outgoing_response) != 0) {
				ERROR("Failed to delete sent outgoing message!\n");
			}

			return -1;
		}

		if (outgoing_response->flags & JSONRPC_RESPONSE_FLAGS_SENSITIVE) {
			sha256_explicit_bzero(outgoing_response->message->buf.buffer, outgoing_response->message->buf.buf_size);
		}

		if (orange_jsonrpc_response_delete(&outgoing_response) != 0) {
			ERROR("Failed to delete sent outgoing message!\n");
		}
	}

	return 0;
}

static void * _orange_rpc_thread(void * _self) {
	if (_self == NULL) {
		ERROR("Self is null!\n");
		pthread_exit(NULL);
		return NULL;
	}

	struct orange_rpc * self = (struct orange_rpc *)(_self);
	if (self == NULL) {
		ERROR("Self is null!\n");
		pthread_exit(NULL);
		return NULL;
	}

	prctl(PR_SET_NAME, "rpc_thread");

	pthread_mutex_lock(&self->lock);
	while (!self->shutdown) {
		pthread_mutex_unlock(&self->lock);

		const int64_t received_messages = orange_server_recv(self->server, self, _orange_rpc_serve_client_callback);
		if (received_messages > 0) {
			DEBUG("Processed %lli messages\n", received_messages);
		}

		pthread_mutex_lock(&self->lock);
	}
	pthread_mutex_unlock(&self->lock);

	pthread_exit(NULL);
	return NULL;
}

int orange_rpc_new(struct orange_rpc ** out, const orange_server_t server, struct orange * ctx) {
	if (out == NULL) {
		ERROR("Self is null!\n");
		return -1;
	}

	if (ctx == NULL) {
		ERROR("Context is null!\n");
		return -1;
	}

	struct orange_rpc * self = calloc(1, sizeof(struct orange_rpc));
	if (self == NULL) {
		ERROR("Failed to allocate new RPC context!\n");
		return -1;
	}

	self->server = server;
	self->ctx = ctx;
	self->shutdown = 0;

	if (orange_init_rpc_worker(self->ctx, server) != 0) {
		ERROR("Failed to initialize RPC workers!\n");
		free(self);
		return -1;
	}

	if (pthread_mutex_init(&self->lock, NULL) != 0) {
		ERROR("Failed to initialize pthread mutex!\n");
		free(self);
		return -1;
	}

	if (pthread_create(&self->thread, NULL, _orange_rpc_thread, self) != 0) {
		ERROR("Failed to initialize RPC pthread!\n");
		pthread_mutex_destroy(&self->lock);
		free(self);
		return -1;
	}

	*out = self;

	LOG("Initialized RPC server state.\n");

	return 0;
}

void orange_rpc_delete(struct orange_rpc ** _self) {
	if (_self == NULL || *_self == NULL) {
		ERROR("Self is null!\n");
		return;
	}

	struct orange_rpc * self = *_self;

	pthread_mutex_lock(&self->lock);
	self->shutdown = 1;
	pthread_mutex_unlock(&self->lock);

	struct orange_srv_ws * ws = container_of(self->server, struct orange_srv_ws, api);
	pthread_mutex_lock(&ws->qlock);
	pthread_cond_signal(&ws->rx_signal);
	pthread_mutex_unlock(&ws->qlock);

	if (pthread_join(self->thread, NULL) != 0) {
		ERROR("Failed to join RPC thread!\n");
		return;
	}

	pthread_mutex_destroy(&self->lock);

	free(self);
	*_self = NULL;
}
