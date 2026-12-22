//
// Created by riley on 10/25/26.
//

#include "json_rpc.h"

#include "stdarg.h"

#include "internal.h"

int orange_jsonrpc_response_new(struct orange_jsonrpc_response ** out) {
    struct orange_jsonrpc_response * self = calloc(1, sizeof(struct orange_jsonrpc_response));
    if (self == NULL) {
        ERROR("Failed to allocate new jsonrpc response!\n");
        return -1;
    }

    if (orange_blob_init(&self->message.buf, 0) != 0) {
        free(self);
        ERROR("Failed to initialize response blob!\n");
        return -1;
    }

    self->response_table = 0;
    self->status = JSONRPC_RESPONSE_STATUS_UNINITIALIZED;
    self->flags = JSONRPC_RESPONSE_FLAGS_NONE;

    *out = self;

    return 0;
}

void orange_jsonrpc_response_delete(struct orange_jsonrpc_response ** _self) {
    if (_self == NULL || *_self == NULL) {
        return;
    }

    struct orange_jsonrpc_response * self = *_self;

    if (self->status != JSONRPC_RESPONSE_STATUS_COMPLETED && self->status != JSONRPC_RESPONSE_STATUS_ERROR) {
        ERROR("Deleting incomplete JSON-RPC response!\n");
    }

    self->response_table = 0;
    self->status = JSONRPC_RESPONSE_STATUS_DELETED;

    orange_blob_free(&self->message.buf);

    free(self);
    *_self = NULL;
}

int orange_jsonrpc_response_initialize(struct orange_jsonrpc_response * self, const uint64_t peer_id) {
    if (self->status != JSONRPC_RESPONSE_STATUS_UNINITIALIZED) {
        ERROR("Response has already been initialized!\n");
        self->status = JSONRPC_RESPONSE_STATUS_ERROR;
        return -1;
    }

    struct orange_message * message = &self->message;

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
    if (self->status != JSONRPC_RESPONSE_STATUS_INITIALIZED) {
        ERROR("JSON-RPC response not properly initialized!\n");
        return -1;
    }

    struct orange_message * message = &self->message;

    orange_blob_put_string(&message->buf, "id");
    orange_blob_put_u32(&message->buf, request_id);

    self->id = request_id;
    self->status = JSONRPC_RESPONSE_STATUS_ENUMERATED;

    return 0;
}

int orange_jsonrpc_response_complete(struct orange_jsonrpc_response * self) {
    if (self->status != JSONRPC_RESPONSE_STATUS_ENUMERATED && self->status != JSONRPC_RESPONSE_STATUS_ENUMERATION_SKIPPED) {
        ERROR("JSON-RPC response not properly enumerated!\n");
        return -1;
    }

    const struct orange_message * message = &self->message;

    if (self->response_table == ORANGE_BLOB_INVALID_OFFSET) {
        ERROR("Response table is invalid!\n");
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