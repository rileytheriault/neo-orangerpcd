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

#include "internal.h"
#include "crypto/md5.h"
#include "crypto/sha256.h"

#include "websocket/orange_ws_server.h"

#include "blobpack/orange_blob_policy.h"
#include "blobpack/orange_blob_json_enc.h"

static int _rpcmsg_parse_message(const struct orange_blob * blob, uint32_t * request_id, const char ** method_name,
							     const struct orange_blob_field ** params, struct orange_blob * res) {
	struct orange_blob_policy policy[] = {
		{ .name = "jsonrpc", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .flags = ORANGE_BLOB_POLICY_REQUIRED },
		{ .name = "id", .type = ORANGE_BLOB_FIELD_INT32, .value = NULL, .flags = ORANGE_BLOB_POLICY_REQUIRED | ORANGE_BLOB_POLICY_UNSIGNED },
		{ .name = "method", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .flags = ORANGE_BLOB_POLICY_REQUIRED },
		{ .name = "params", .type = ORANGE_BLOB_FIELD_ARRAY, .value = NULL, .flags = ORANGE_BLOB_POLICY_REQUIRED }
	};

	const struct orange_blob_field * field = orange_blob_field_first_child(orange_blob_head(blob));

	if (orange_blob_field_parse_table_values(field, policy, 4, res) != 0) {
		return -1;
	}

	const char * client_jsonrpc_version = orange_blob_field_get_string(policy[0].value);
	if (strcmp(client_jsonrpc_version, SERVER_JSONRPC_VERSION) != 0) {
		orange_blob_add_jsonrpc_error(res, JSONRPC_ERROR_CODE_INVALID_REQUEST,
			"Invalid JSON-RPC version! Server version is JSON-RPC %s.", SERVER_JSONRPC_VERSION);
		return -1;
	}

	*request_id = orange_blob_field_get_uint(policy[1].value);
	*method_name = orange_blob_field_get_string(policy[2].value);
	*params = policy[3].value;

	return 0;
}

static int _rpcmsg_parse_list(const struct orange_blob_field * params, const char ** sid,
							  const char ** filter, struct orange_blob * res) {
	struct orange_blob_policy policy[] = {
		{ .name = "sid", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .flags = ORANGE_BLOB_POLICY_REQUIRED },
		{ .name = "filter", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .flags = ORANGE_BLOB_POLICY_OPTIONAL }
	};

	if (orange_blob_field_parse_array_values(params, policy, 2, res) != 0) {
		return -1;
	}

	*sid = orange_blob_field_get_string(policy[0].value);
	const uint32_t sid_len = orange_blob_field_data_length(policy[0].value) - 1;
	if (sid_len != ORANGE_SESSION_ID_LENGTH) {
		orange_blob_add_jsonrpc_error(res, JSONRPC_ERROR_CODE_INVALID_PARAMS,
			"Invalid session ID length!");
		return -1;
	}

	if (policy[1].value != NULL) {
		*filter = orange_blob_field_get_string(policy[1].value);
		const uint32_t filter_len = orange_blob_field_data_length(policy[1].value) - 1;
		if (filter_len > ORANGE_MAX_LIST_FILTER_LENGTH) {
			orange_blob_add_jsonrpc_error(res, JSONRPC_ERROR_CODE_INVALID_PARAMS,
				"Username length of %zu characters exceeds max of %i characters!\n",
				filter_len, ORANGE_MAX_USERNAME_LENGTH);
			return -1;
		}
	}

	return 0;
}

static int _rpcmsg_parse_challenge(const struct orange_blob_field * params, const char ** username, struct orange_blob * res) {
	struct orange_blob_policy policy[] = {
		{ .name = "username", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .flags = ORANGE_BLOB_POLICY_REQUIRED }
	};

	if (orange_blob_field_parse_array_values(params, policy, 1, res) != 0) {
		return -1;
	}

	*username = orange_blob_field_get_string(policy[0].value);

	const size_t username_len = strlen(*username);
	if (username_len > ORANGE_MAX_USERNAME_LENGTH) {
		orange_blob_add_jsonrpc_error(res, JSONRPC_ERROR_CODE_INVALID_PARAMS,
			"Username length of %zu characters exceeds max of %i characters!\n",
			username_len, ORANGE_MAX_USERNAME_LENGTH);
		return -1;
	}

	return 0;
}

static int _rpcmsg_parse_login(const struct orange_blob_field * params, const char ** username, const char ** client_response,
							   const char ** client_challenge, const char ** totp_response, struct orange_blob * res) {
	struct orange_blob_policy policy[] = {
		{ .name = "username", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .flags = ORANGE_BLOB_POLICY_REQUIRED },
		{ .name = "challenge_response", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .flags = ORANGE_BLOB_POLICY_REQUIRED },
		{ .name = "client_challenge", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .flags = ORANGE_BLOB_POLICY_REQUIRED },
		{ .name = "totp_response", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .flags = ORANGE_BLOB_POLICY_OPTIONAL }
	};

	if (orange_blob_field_parse_array_values(params, policy, 4, res) != 0) {
		return -1;
	}

	*username = orange_blob_field_get_string(policy[0].value);
	*client_response = orange_blob_field_get_string(policy[1].value);
	*client_challenge = orange_blob_field_get_string(policy[2].value);

	const uint32_t username_len = orange_blob_field_data_length(policy[0].value) - 1;
	const uint32_t response_len = orange_blob_field_data_length(policy[1].value) - 1;
	const uint32_t challenge_len = orange_blob_field_data_length(policy[2].value) - 1;

	if (username_len < ORANGE_MIN_USERNAME_LENGTH) {
		orange_blob_add_jsonrpc_error(res, JSONRPC_ERROR_CODE_INVALID_PARAMS,
			"Username length must be at least %i characters!\n", ORANGE_MIN_USERNAME_LENGTH);
		return -1;
	}

	if (username_len > ORANGE_MAX_USERNAME_LENGTH) {
		orange_blob_add_jsonrpc_error(res, JSONRPC_ERROR_CODE_INVALID_PARAMS,
			"Username length of %zu characters exceeds max of %i characters!\n",
			username_len, ORANGE_MAX_USERNAME_LENGTH);
		return -1;
	}

#if ORANGE_ALLOW_MD5_AUTHENTICATION
	if (response_len != MD5_HASH_SIZE * 2 && response_len != SHA256_HASH_SIZE * 2) {
#else
	if (response_len != SHA256_HASH_SIZE * 2) {
#endif
		orange_blob_add_jsonrpc_error(res, JSONRPC_ERROR_CODE_INVALID_PARAMS,
			"Invalid challenge response length!");
		return -1;
	}

	if (challenge_len < ORANGE_MIN_CLIENT_CHALLENGE_LENGTH || challenge_len > ORANGE_MAX_CLIENT_CHALLENGE_LENGTH) {
		orange_blob_add_jsonrpc_error(res, JSONRPC_ERROR_CODE_INVALID_PARAMS,
			"Invalid client challenge length!");
		return -1;
	}

	if (policy[3].value != NULL) {
		*totp_response = orange_blob_field_get_string(policy[3].value);
		if (strlen(*totp_response) != SHA256_HASH_SIZE * 2) {
			orange_blob_add_jsonrpc_error(res, JSONRPC_ERROR_CODE_INVALID_PARAMS,
				"Invalid TOTP response length!");
			return -1;
		}
	}

	return 0;
}

static int _rpcmsg_parse_logout(const struct orange_blob_field * params, const char ** sid, struct orange_blob * res) {
	struct orange_blob_policy policy[] = {
		{ .name = "sid", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .flags = ORANGE_BLOB_POLICY_REQUIRED },
	};

	if (orange_blob_field_parse_array_values(params, policy, 1, res) != 0) {
		return -1;
	}

	*sid = orange_blob_field_get_string(policy[0].value);

	const uint32_t sid_len = orange_blob_field_data_length(policy[0].value) - 1;
	if (sid_len != ORANGE_SESSION_ID_LENGTH) {
		orange_blob_add_jsonrpc_error(res, JSONRPC_ERROR_CODE_INVALID_PARAMS,
			"Invalid session ID length!");
		return -1;
	}

	return 0;
}

static int _orange_rpc_process_request(const struct orange_rpc * self, struct orange_message * incoming_message,
	struct orange_jsonrpc_response ** outgoing_response, struct orange_srv_ws_client * client) {
	if (orange_debug_level >= ORANGE_DBG_TRACE) {
		char * json = NULL;
		size_t json_length = 0;
		if (orange_blob_field_to_formatted_json(
			orange_blob_field_first_child(orange_blob_head(&incoming_message->buf)), 0, &json, &json_length) == 0) {
			TRACE("Got message from %llu: %s\n", incoming_message->peer, json);
			free(json);
		}
	}

	struct orange_jsonrpc_response * jsonrpc_response = NULL;
	if (orange_jsonrpc_response_new(&jsonrpc_response) != 0) {
		orange_message_delete(&incoming_message);
		ERROR("Failed to create new JSON-RPC response!\n");
		return -1;
	}
	struct orange_message * res = &jsonrpc_response->message;
	if (orange_jsonrpc_response_initialize(jsonrpc_response, incoming_message->peer) != 0) {
		orange_jsonrpc_response_delete(&jsonrpc_response);
		orange_message_delete(&incoming_message);
		ERROR("Failed to initialize JSON-RPC response!\n");
		return -1;
	}

	uint32_t request_id = 0;
	const char * rpc_method = NULL;
	const struct orange_blob_field * params = NULL;
	if (_rpcmsg_parse_message(&incoming_message->buf, &request_id, &rpc_method,
		(const struct orange_blob_field **)(&params), &res->buf) != 0) {
		jsonrpc_response->status = JSONRPC_RESPONSE_STATUS_ENUMERATION_SKIPPED;
		goto finish;
	}
	orange_jsonrpc_response_enumerate(jsonrpc_response, request_id);

	if (strcmp(rpc_method, "call") == 0) {
		struct orange_blob_policy policy[] = {
			{ .name = "sid", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .flags = ORANGE_BLOB_POLICY_REQUIRED },
			{ .name = "object", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .flags = ORANGE_BLOB_POLICY_REQUIRED },
			{ .name = "method", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .flags = ORANGE_BLOB_POLICY_REQUIRED },
			{ .name = "args", .type = ORANGE_BLOB_FIELD_TABLE, .value = NULL, .flags = ORANGE_BLOB_POLICY_REQUIRED }
		};
		if (orange_blob_field_parse_array_values(params, policy, 4, &res->buf) != 0) {
			goto finish;
		}
		const uint32_t sid_len = orange_blob_field_data_length(policy[0].value) - 1;
		if (sid_len != ORANGE_SESSION_ID_LENGTH) {
			orange_blob_add_jsonrpc_error(&res->buf, JSONRPC_ERROR_CODE_INVALID_PARAMS,
				"Invalid session ID length!");
			goto finish;
		}
		const char * sid = orange_blob_field_get_string(policy[0].value);
		if (orange_call(self->ctx, &incoming_message->buf, sid, policy[1].value,
			policy[2].value, policy[3].value, jsonrpc_response) > 0) {
			free(incoming_message);
			return 1; // rpc worker threads are given ownership of request arguments buffer and jsonrpc_response
		}
	} else if (strcmp(rpc_method, "list") == 0) {
		const char * sid = NULL;
		const char * path = NULL;

		if (_rpcmsg_parse_list(params, &sid, &path, &res->buf) == 0) {
			orange_list(self->ctx, sid, path, &res->buf);
		}
	} else if (strcmp(rpc_method, "challenge") == 0) {
		const char * username = NULL;

		if (_rpcmsg_parse_challenge(params, &username, &res->buf) == 0) {
			char * ip_address = NULL;

			pthread_mutex_lock(&client->lock);
			LOG("Received login challenge & salt request from ip: %s\n", client->ip_address);
			pthread_mutex_unlock(&client->lock);

			orange_challenge(self->ctx, username, incoming_message->peer, &res->buf);
		}

		orange_blob_reset(&incoming_message->buf);
	} else if (strcmp(rpc_method, "login") == 0) {
		const char * username = NULL;
		const char * client_response = NULL;
		const char * client_challenge = NULL;
		const char * totp_response = NULL;

		if (_rpcmsg_parse_login(params, &username, &client_response, &client_challenge, &totp_response, &res->buf) == 0) {
			pthread_mutex_lock(&client->lock);
			LOG("Received login request from ip: %s\n", client->ip_address);
			pthread_mutex_unlock(&client->lock);

			if (orange_login(self->ctx, username, client_response, client_challenge, totp_response, incoming_message->peer, &res->buf) < 0) {
				ERROR("Login returned error status code when attempting login!\n");
			}
		}

		orange_blob_reset(&incoming_message->buf);
	} else if (strcmp(rpc_method, "logout") == 0) {
		const char * sid = NULL;

		if (_rpcmsg_parse_logout(params, &sid, &res->buf) == 0) {
			if (orange_logout(self->ctx, sid, &res->buf) != 0) {
				ERROR("Logout returned error status code!\n");
			}
		}
	} else {
		orange_blob_add_jsonrpc_error(&res->buf, JSONRPC_ERROR_METHOD_NOT_FOUND);
	}

finish:
	orange_message_delete(&incoming_message);
	orange_jsonrpc_response_complete(jsonrpc_response);
	*outgoing_response = jsonrpc_response;
	return 0;
}

static int _orange_rpc_serve_client_callback(void * _self, struct orange_srv_ws_client * client, struct orange_message * incoming_message) {
	TRACE("Processing message from client: %llu\n", incoming_message->peer);

	if (incoming_message->buf.buffer == NULL) {
		ERROR("Incoming websocket message has null blob buffer!\n");
		return -1;
	}

	const struct orange_rpc * self = (struct orange_rpc *)(_self);

	struct orange_jsonrpc_response * outgoing_response = NULL;

	const int status_code = _orange_rpc_process_request(self, incoming_message, &outgoing_response, client);

	if (status_code == 0) {
		if (outgoing_response == NULL) {
			ERROR("Outgoing response is null!\n");
			return -1;
		}

		if (orange_debug_level >= ORANGE_DBG_TRACE) {
			char * json = NULL;
			size_t json_length = 0;
			if (orange_blob_field_to_json(
				orange_blob_field_first_child(orange_blob_head(&outgoing_response->message.buf)),
				&json, &json_length) == 0) {
				TRACE("Sending back: %s\n", json);
				free(json);
			}
		}

		if (orange_server_send_to(self->server, outgoing_response, client) != 0) {
			ERROR("Failed to send response!\n");
			orange_jsonrpc_response_delete(&outgoing_response);
			return -1;
		}

		orange_jsonrpc_response_delete(&outgoing_response);
	}

	return 0;
}

static void * _orange_rpc_thread(void * _self) {
	struct orange_rpc * self = (struct orange_rpc *)(_self);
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

	TRACE("Main RPC thread exiting...\n");
	pthread_exit(NULL);
	return NULL;
}

int orange_rpc_new(struct orange_rpc ** out, const orange_server_t server, struct orange * ctx) {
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

	INFO("Initialized RPC server state.\n");

	return 0;
}

void orange_rpc_delete(struct orange_rpc ** _self) {
	if (_self == NULL || *_self == NULL) {
		return;
	}

	struct orange_rpc * self = *_self;

	pthread_mutex_lock(&self->lock);
	self->shutdown = 1;
	pthread_mutex_unlock(&self->lock);

	orange_server_signal(self->server);

	if (pthread_join(self->thread, NULL) != 0) {
		ERROR("Failed to join RPC thread!\n");
		return;
	}

	pthread_mutex_destroy(&self->lock);

	INFO("Joined RPC thread.\n");

	free(self);
	*_self = NULL;
}
