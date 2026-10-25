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
#include <pthread.h>
#include <unistd.h>
#include <syslog.h>
#include <sys/prctl.h>

#include "orange.h"
#include "orange_rpc.h"
#include "orange_eq.h"
#include "internal.h"
#include "util.h"

#include "json_rpc.h"

#define WORKER_TIMEOUT_US 10000000UL

struct request_record {
	struct avl_node avl; 
	char *name; 
	struct timespec ts_expired; 
}; 

// TODO: All of these rpcmsg_parse_* messages are broken and need to be rewritten.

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


#ifdef CONFIG_THREADS
static int orange_rpc_process_requests(struct orange_rpc * self) {
#else 
int orange_rpc_process_requests(struct orange_rpc * self) {
#endif
	struct orange_message * incoming_message = NULL;
	struct timespec tss, tse;

	if (self == NULL) {
		ERROR("orange_rpc_process_requests: Self is null!\n");
		return -1;
	}

	const int ret = orange_server_recv(self->server, &incoming_message, self->timeout_us);

	if (ret < 0) {
		return ret; 
	}

	if (incoming_message == NULL) {
		return -EOF;
	}

	if (incoming_message->buf.buf == NULL) {
		ERROR("orange_rpc_process_requests: Incoming message's buffer's blob buffer is null!\n");
		return -1;
	}

	if(orange_debug_level >= JUCI_DBG_DEBUG){
		DEBUG("orange_rpc_process_requests: Got message from %08x: ", incoming_message->peer);
		blob_dump_json(&incoming_message->buf);
	}

	struct orange_jsonrpc_response * jsonrpc_response = NULL;

	if (orange_jsonrpc_response_new(&jsonrpc_response) != 0) {
		ERROR("orange_rpc_process_requests: Failed to create new JSON-RPC response!\n");
		return -1;
	}

	struct orange_message * result = jsonrpc_response->message;

	if (result == NULL) {
		ERROR("orange_rpc_process_requests: Failed to create new JSON-RPC response message!\n");
		return -1;
	}

	if (orange_jsonrpc_response_initialize(jsonrpc_response, incoming_message->peer) != 0) {
		ERROR("orange_rpc_process_requests: Failed to initialize JSON-RPC response!\n");

		orange_jsonrpc_response_delete(&jsonrpc_response);

		return -1;
	}

	uint32_t request_id = 0;
	const char * rpc_method = NULL;
	struct blob_field * params = NULL;

	if (_rpcmsg_parse_message(&incoming_message->buf, &request_id, &rpc_method, (const struct blob_field **)(&params), &result->buf) != 0) {
		orange_message_delete(&incoming_message);

		jsonrpc_response->status = JSONRPC_RESPONSE_STATUS_ENUMERATION_SKIPPED;
		orange_jsonrpc_response_complete(jsonrpc_response);

		DEBUG("sending back: ");
		blob_field_dump_json(blob_field_first_child(blob_head(&result->buf)));

		orange_server_send(self->server, &result);

		orange_jsonrpc_response_delete(&jsonrpc_response);

		return 0;
	}

	orange_jsonrpc_response_enumerate(jsonrpc_response, request_id);

	if (strcmp(rpc_method, "call") == 0) {
		const char * sid = NULL;
		const char * object = NULL;
		const char * method = NULL;
		const struct blob_field * request_arguments_list = NULL;

		if (_rpcmsg_parse_call(params, &sid, &object, &method, &request_arguments_list, &result->buf) == 0) {
			orange_call(self->ctx, sid, object, method, request_arguments_list, &result->buf);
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
				char peer_id[32];
				snprintf(peer_id, sizeof(peer_id), "%08x", incoming_message->peer);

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
					ERROR("orange_rpc_process_requests: Failed to create challenge for user %s!\n", username);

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
			char peer_id[32];
			snprintf(peer_id, sizeof(peer_id), "%08x", incoming_message->peer);

			if (orange_login(self->ctx, username, client_response, client_challenge, peer_id, &result->buf) != 0) {
				ERROR("orange_rpc_process_requests: Login returned error status code when attempting login!\n");
			}
		}
	} else if (strcmp(rpc_method, "logout") == 0) {
		const char * sid = NULL;

		if (_rpcmsg_parse_logout(params, &sid, &result->buf) == 0) {
			if (orange_logout(self->ctx, sid, &result->buf) != 0) {
				ERROR("orange_rpc_process_requests: Logout returned error status code when attempting login!\n");
			}
		}
	} else {
		orange_blob_add_jsonrpc_error(&result->buf, JSONRPC_ERROR_METHOD_NOT_FOUND);
	}

	orange_message_delete(&incoming_message);

	orange_jsonrpc_response_complete(jsonrpc_response);

	if (orange_debug_level >= JUCI_DBG_TRACE){
		DEBUG("sending back: ");
		blob_field_dump_json(blob_field_first_child(blob_head(&result->buf)));
	}

	orange_server_send(self->server, &result);

	orange_jsonrpc_response_delete(&jsonrpc_response);

	return 0;
}

static void *_event_queue_task(void *ptr){
	struct orange_rpc *self = (struct orange_rpc*) ptr; 
	struct orange_eq eq; 

	prctl(PR_SET_NAME, "local_event_queue"); 
	if(orange_eq_open(&eq, NULL, true) != 0){
		perror("Unable to open local message queue"); 
		fprintf(stderr, "If you see 'Function not implemented' above, then enable CONFIG_POSIX_MQUEUE in your kernel to use local events\n");  
		return NULL; 
	}

	pthread_mutex_lock(&self->lock); 
	while(!self->shutdown){
		pthread_mutex_unlock(&self->lock); 
		struct blob b; 
		if(orange_eq_recv(&eq, &b) <= 0) goto cont;
		const struct blob_field *name = blob_field_first_child(blob_head(&b)); 
		const struct blob_field *data = blob_field_next_child(blob_head(&b), name); 
		if(!name || !data ) goto cont;  
		orange_rpc_broadcast_event(self, blob_field_get_string(name), data); 		
	cont: 
		pthread_mutex_lock(&self->lock); 
	}
	pthread_mutex_unlock(&self->lock); 

	orange_eq_close(&eq); 

	DEBUG("rpc queue listener exiting..\n"); 
	pthread_exit(0); 
	return NULL; 
}

#ifdef CONFIG_THREADS
static void *_request_dispatcher(void *ptr){
	struct orange_rpc *self = (struct orange_rpc*)ptr; 
	prctl(PR_SET_NAME, "request_dispatcher"); 
	pthread_mutex_lock(&self->lock); 
	while(!self->shutdown){
		sem_wait(&self->sem_bw); 
		pthread_mutex_unlock(&self->lock); 
		orange_rpc_process_requests(self);
		pthread_mutex_lock(&self->lock); 
		sem_post(&self->sem_bw); 
	}
	DEBUG("rpc request dispatcher exiting..\n"); 
	pthread_mutex_unlock(&self->lock); 
	pthread_exit(0); 
	return NULL; 
}

// NOTE: there is always a possibility that some errornous script will go into an infinite loop and subsequent calls to it will consume all our worker threads. 
// this is highly critical so we need to monitor for it
static void *_request_monitor(void *ptr){
	struct orange_rpc *self = (struct orange_rpc*)ptr; 
	prctl(PR_SET_NAME, "request_monitor"); 
	pthread_mutex_lock(&self->lock); 
	while(!self->shutdown){
		struct request_record *req, *tmp; 
		int hanged = 0; 
		avl_for_each_element_safe(&self->requests, req, avl, tmp){
			if(timespec_expired(&req->ts_expired)){
				syslog(LOG_CRIT, "request %s may have hanged. You can ignore this message if this is expected.", req->name); 
				DEBUG("Request %s may have hanged!\n", req->name); 
				hanged++; 
			}
		}
		pthread_mutex_unlock(&self->lock); 
		sleep(5); 
		pthread_mutex_lock(&self->lock); 
	}
	pthread_mutex_unlock(&self->lock); 
	DEBUG("rpc monitor exiting..\n"); 
	pthread_exit(0); 
	return NULL; 
}
#endif 

void orange_rpc_init(struct orange_rpc *self, orange_server_t server, struct orange *ctx, unsigned long long timeout_us, unsigned int num_workers){
	self->server = server; 
	self->ctx = ctx; 
	self->timeout_us = timeout_us; 
	self->shutdown = 0; 
	self->num_workers = num_workers; 
	avl_init(&self->requests, avl_strcmp, true, NULL);

	if(num_workers == 0) num_workers = 1; 
	self->threads = malloc(num_workers * sizeof(pthread_t)); 
	memset(self->threads, 0, num_workers * sizeof(pthread_t)); 

	pthread_mutex_init(&self->lock, NULL); 
	sem_init(&self->sem_bw, false, num_workers); 

	#if CONFIG_THREADS
	// start threads that will be handling rpc messages
	for(unsigned int c = 0; c < num_workers; c++){
		pthread_create(&self->threads[c], NULL, _request_dispatcher, self); 
	}

	// start a monitor thread to check periodically if we are running out of workers
	pthread_create(&self->monitor, NULL, _request_monitor, self); 

	#endif

	// start event queue task
	pthread_create(&self->eq_task, NULL, _event_queue_task, self);   
}

void orange_rpc_deinit(struct orange_rpc *self){
	pthread_mutex_lock(&self->lock); 
	self->shutdown = 1; 
	pthread_mutex_unlock(&self->lock); 
	for(unsigned c = 0; c < self->num_workers; c++){
		pthread_join(self->threads[c], NULL); 
	}
	pthread_join(self->eq_task, NULL); 
	pthread_join(self->monitor, NULL); 
	pthread_mutex_destroy(&self->lock); 
	free(self->threads); 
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
