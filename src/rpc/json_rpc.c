//
// Created by riley on 10/25/26.
//

#include "json_rpc.h"

#include "stdarg.h"

#include "utils/internal.h"

int orange_jsonrpc_response_new(struct orange_jsonrpc_response ** out) {
    if (out == NULL) {
        ERROR("Param is null!\n");
        return -1;
    }

    struct orange_jsonrpc_response * response = calloc(1, sizeof(struct orange_jsonrpc_response));

    if (response == NULL) {
        ERROR("Failed to allocate new jsonrpc response!\n");
        return -1;
    }

    response->message = NULL;

    if (orange_message_new(&response->message) != 0) {
        ERROR("Failed to create new response message!\n");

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
        ERROR("Self is null!\n");
        return -1;
    }

    if ((*self)->status != JSONRPC_RESPONSE_STATUS_COMPLETED && (*self)->status != JSONRPC_RESPONSE_STATUS_ERROR) {
        ERROR("Deleting incomplete JSON-RPC response!\n");
    }

    (*self)->response_table = 0;
    (*self)->status = JSONRPC_RESPONSE_STATUS_DELETED;

    if ((*self)->message != NULL) {
        if (orange_message_delete(&(*self)->message) != 0) {
            ERROR("Failed to delete underlying message!\n");
        }
        (*self)->message = NULL;
    } else {
        ERROR("Underlying message is null!\n");
    }

    if (*self != NULL) {
        free(*self);
        *self = NULL;
    }

    return 0;
}

int orange_jsonrpc_response_initialize(struct orange_jsonrpc_response * self, const uint64_t peer_id) {
    if (self == NULL) {
        ERROR("Self is null!\n");
        return -1;
    }

    if (self->status != JSONRPC_RESPONSE_STATUS_UNINITIALIZED) {
        ERROR("Response has already been initialized!\n");

        self->status = JSONRPC_RESPONSE_STATUS_ERROR;

        return -1;
    }

    struct orange_message * message = self->message;
    if (message == NULL) {
        ERROR("Underlying message is null!\n");

        self->status = JSONRPC_RESPONSE_STATUS_ERROR;

        return -1;
    }

    message->peer = peer_id;

    self->response_table = orange_blob_open_table(&message->buf);
    if (self->response_table == ORANGE_BLOB_INVALID_OFFSET) {
        ERROR("Failed to open response table!\n");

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
        ERROR("Self is null!\n");
        return -1;
    }

    if (self->status != JSONRPC_RESPONSE_STATUS_INITIALIZED) {
        ERROR("JSON-RPC response not properly initialized!\n");
        return -1;
    }

    struct orange_message * message = self->message;
    if (message == NULL) {
        ERROR("Underlying message is null!\n");

        self->status = JSONRPC_RESPONSE_STATUS_ERROR;

        return -1;
    }

    orange_blob_put_string(&message->buf, "id");
    orange_blob_put_u32(&message->buf, request_id);

    self->id = request_id;
    self->status = JSONRPC_RESPONSE_STATUS_ENUMERATED;

    return 0;
}

int orange_jsonrpc_response_complete(struct orange_jsonrpc_response * self) {
    if (self == NULL) {
        ERROR("Self is null!\n");
        return -1;
    }

    if (self->status != JSONRPC_RESPONSE_STATUS_ENUMERATED && self->status != JSONRPC_RESPONSE_STATUS_ENUMERATION_SKIPPED) {
        ERROR("JSON-RPC response not properly enumerated!\n");
        return -1;
    }

    const struct orange_message * message = self->message;
    if (message == NULL || message->buf.buffer == NULL) {
        ERROR("Underlying message is null!\n");

        self->status = JSONRPC_RESPONSE_STATUS_ERROR;

        return -1;
    }

    if (self->response_table == ORANGE_BLOB_INVALID_OFFSET) {
        ERROR("Response table is null!\n");

        self->status = JSONRPC_RESPONSE_STATUS_ERROR;

        return -1;
    }

    orange_blob_close_table(&message->buf, self->response_table);

    self->status = JSONRPC_RESPONSE_STATUS_COMPLETED;

    return 0;
}

int orange_blob_add_jsonrpc_error(struct orange_blob * response_buffer, const int16_t code, const char * format_str, ...) {
    if (response_buffer == NULL || format_str == NULL) {
        ERROR("Param is null!\n");
        return -1;
    }

    char error_msg_buf[256];

    va_list args;
    va_start(args, format_str);
    const int snprintf_ret1 = vsnprintf(error_msg_buf, sizeof(error_msg_buf), format_str, args);
    va_end(args);

    if (snprintf_ret1 < 0) {
        ERROR("snprintf returned error!\n");
        return -1;
    }

    char * buf = NULL;

    if (snprintf_ret1 >= sizeof(error_msg_buf)) {
        buf = malloc(snprintf_ret1);
        if (buf == NULL) {
            ERROR("Failed to allocate error buffer!\n");
            return -1;
        }
        va_start(args, format_str);
        const int snprintf_ret2 = vsnprintf(buf, snprintf_ret1, format_str, args);
        va_end(args);
        if (snprintf_ret2 < 0 || snprintf_ret2 > snprintf_ret1) {
            free(buf);
            return -1;
        }

    } else {
        buf = error_msg_buf;
    }

    orange_blob_put_string(response_buffer, "error");
    const orange_blob_offset_t table = orange_blob_open_table(response_buffer);

    orange_blob_put_string(response_buffer, "str");
    if (orange_blob_put_string(response_buffer, buf) == NULL) {
        goto error;
    }

    orange_blob_put_string(response_buffer, "code");
    orange_blob_put_i32(response_buffer, code);

    orange_blob_close_table(response_buffer, table);

    if (snprintf_ret1 >= sizeof(error_msg_buf)) {
        free(buf);
    }
    return 0;

error:
    if (snprintf_ret1 >= sizeof(error_msg_buf)) {
        free(buf);
    }
    return -1;
}