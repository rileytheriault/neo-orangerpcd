//
// Created by riley on 10/25/26.
//

#include "json_rpc.h"

#include "stdarg.h"

#include "utils/internal.h"

int orange_jsonrpc_response_new(struct orange_jsonrpc_response ** out) {
    if (out == NULL) {
        ERROR("orange_jsonrpc_response_new: Param is null!\n");
        return -1;
    }

    struct orange_jsonrpc_response * response = calloc(1, sizeof(struct orange_jsonrpc_response));

    if (response == NULL) {
        ERROR("orange_jsonrpc_response_new: Failed to allocate new jsonrpc response!\n");
        return -1;
    }

    response->message = NULL;

    if (orange_message_new(&response->message) != 0) {
        ERROR("orange_jsonrpc_response_new: Failed to create new response message!\n");

        free(response);

        return -1;
    }

    response->response_table = 0;
    response->status = JSONRPC_RESPONSE_STATUS_UNINITIALIZED;
    response->flags = JSONRPC_RESPONSE_FLAGS_NONE;

    *out = response;

    return 0;
}

int orange_jsonrpc_response_delete(struct orange_jsonrpc_response ** self) {
    if (self == NULL || *self == NULL) {
        ERROR("orange_jsonrpc_response_delete: Self is null!\n");
        return -1;
    }

    if ((*self)->status != JSONRPC_RESPONSE_STATUS_COMPLETED && (*self)->status != JSONRPC_RESPONSE_STATUS_ERROR) {
        ERROR("orange_jsonrpc_response_delete: Deleting incomplete JSON-RPC response!\n");
    }

    (*self)->response_table = 0;
    (*self)->status = JSONRPC_RESPONSE_STATUS_DELETED;

    if ((*self)->message != NULL) {
        if (orange_message_delete(&(*self)->message) != 0) {
            ERROR("orange_jsonrpc_response_delete: Failed to delete underlying message!\n");
        }
        (*self)->message = NULL;
    } else {
        ERROR("orange_jsonrpc_response_delete: Underlying message is null!\n");
    }

    if (*self != NULL) {
        free(*self);
        *self = NULL;
    }

    return 0;
}

int orange_jsonrpc_response_initialize(struct orange_jsonrpc_response * self, const uint64_t peer_id) {
    if (self == NULL) {
        ERROR("orange_jsonrpc_response_initialize: Self is null!\n");
        return -1;
    }

    if (self->status != JSONRPC_RESPONSE_STATUS_UNINITIALIZED) {
        ERROR("orange_jsonrpc_response_initialize: Response has already been initialized!\n");

        self->status = JSONRPC_RESPONSE_STATUS_ERROR;

        return -1;
    }

    struct orange_message * message = self->message;
    if (message == NULL) {
        ERROR("orange_jsonrpc_response_initialize: Underlying message is null!\n");

        self->status = JSONRPC_RESPONSE_STATUS_ERROR;

        return -1;
    }

    message->peer = peer_id;

    self->response_table = orange_blob_open_table(&message->buf);
    if (self->response_table == ORANGE_BLOB_INVALID_OFFSET) {
        ERROR("orange_jsonrpc_response_initialize: Failed to open response table!\n");

        self->status = JSONRPC_RESPONSE_STATUS_ERROR;

        return -1;
    }

    orange_blob_put_string(&message->buf, "jsonrpc");
    orange_blob_put_string(&message->buf, SERVER_JSONRPC_VERSION);

    self->status = JSONRPC_RESPONSE_STATUS_INITIALIZED;

    return 0;
}

int orange_jsonrpc_response_enumerate(struct orange_jsonrpc_response * self, const uint32_t request_id) {
    if (self == NULL) {
        ERROR("orange_jsonrpc_response_enumerate: Self is null!\n");
        return -1;
    }

    if (self->status != JSONRPC_RESPONSE_STATUS_INITIALIZED) {
        ERROR("orange_jsonrpc_response_enumerate: JSON-RPC response not properly initialized!\n");
        return -1;
    }

    struct orange_message * message = self->message;
    if (message == NULL) {
        ERROR("orange_jsonrpc_response_enumerate: Underlying message is null!\n");

        self->status = JSONRPC_RESPONSE_STATUS_ERROR;

        return -1;
    }

    orange_blob_put_string(&message->buf, "id");
    orange_blob_put_int(&message->buf, request_id);

    self->status = JSONRPC_RESPONSE_STATUS_ENUMERATED;

    return 0;
}

int orange_jsonrpc_response_complete(struct orange_jsonrpc_response * self) {
    if (self == NULL) {
        ERROR("orange_jsonrpc_response_complete: Self is null!\n");
        return -1;
    }

    if (self->status != JSONRPC_RESPONSE_STATUS_ENUMERATED && self->status != JSONRPC_RESPONSE_STATUS_ENUMERATION_SKIPPED) {
        ERROR("orange_jsonrpc_response_complete: JSON-RPC response not properly enumerated!\n");
        return -1;
    }

    const struct orange_message * message = self->message;
    if (message == NULL || message->buf.buffer == NULL) {
        ERROR("orange_jsonrpc_response_complete: Underlying message is null!\n");

        self->status = JSONRPC_RESPONSE_STATUS_ERROR;

        return -1;
    }

    if (self->response_table == ORANGE_BLOB_INVALID_OFFSET) {
        ERROR("orange_jsonrpc_response_complete: Response table is null!\n");

        self->status = JSONRPC_RESPONSE_STATUS_ERROR;

        return -1;
    }

    orange_blob_close_table(&message->buf, self->response_table);

    self->status = JSONRPC_RESPONSE_STATUS_COMPLETED;

    return 0;
}

int orange_blob_add_jsonrpc_error(struct orange_blob * response_buffer, const int16_t code, const char * format_str, ...) {
    if (response_buffer == NULL || format_str == NULL) {
        ERROR("orange_blob_add_jsonrpc_error: Param is null!\n");
        return -1;
    }

    va_list args;
    va_start(args, format_str);

    char error_msg_buf[256];
    vsnprintf(error_msg_buf, sizeof(error_msg_buf), format_str, args);

    va_end(args);

    orange_blob_put_string(response_buffer, "error");
    const orange_blob_offset_t table = orange_blob_open_table(response_buffer);

    orange_blob_put_string(response_buffer, "str");
    orange_blob_put_string(response_buffer, error_msg_buf);

    orange_blob_put_string(response_buffer, "code");
    orange_blob_put_i32(response_buffer, code);

    orange_blob_close_table(response_buffer, table);

    return 0;
}