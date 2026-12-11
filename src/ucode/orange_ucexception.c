//
// Created by Riley J. Theriault (she/her) on 12/10/26.
// Email: rileyjtheriault@gmail.com
//

#include "orange_ucexception.h"

#include "config.h"
#include "ucode/orange_ucobject.h"
#include "blobpack/orange_blob_json_enc.h"
#include "rpc/json_rpc.h"
#include "utils/internal.h"
#include "utils/crypto/sha256.h"

int orange_ucexception_init(struct orange_ucexception * exception, const size_t buffer_size) {
    exception->buffer_size = buffer_size > 512 ? buffer_size : 512;
    exception->buffer = malloc(exception->buffer_size);
    if (exception->buffer == NULL) {
        ERROR("Failed to allocate buffer for exception!\n");
        return -1;
    }
    sha256_explicit_bzero(exception->buffer, buffer_size);
    exception->offset = exception->buffer;
    return 0;
}

void orange_ucexception_free(struct orange_ucexception * exception) {
    if (exception == NULL) {
        return;
    }
    free(exception->buffer);
    exception->buffer = NULL;
    exception->buffer_size = 0;
    exception->offset = NULL;
}

int orange_ucexception_check(struct orange_ucexception * exception, const size_t n) {
    if (exception->offset + n >= exception->buffer + exception->buffer_size) {
        const size_t new_size = (exception->buffer_size + n) << 1;
        const size_t offset_idx = (size_t)(exception->offset - exception->buffer);
        char * new_buffer = realloc(exception->buffer, new_size);
        if (new_buffer == NULL) {
            return -1;
        }
        exception->buffer = new_buffer;
        exception->buffer_size = new_size;
        exception->offset = exception->buffer + offset_idx;
    }
    return 0;
}

int orange_ucexception_put(struct orange_ucexception * exception, const char * fmt, ...) {
    va_list args;
    va_start(args, fmt);
    size_t remaining = (size_t)(exception->buffer + exception->buffer_size - exception->offset);
    int snprintf_ret = vsnprintf(exception->offset, remaining, fmt, args);
    va_end(args);

    if (snprintf_ret < 0) {
        return -1;
    }

    if (snprintf_ret >= exception->buffer_size) {
        if (orange_ucexception_check(exception, snprintf_ret) != 0) {
            return -1;
        }
        remaining = (size_t)(exception->buffer + exception->buffer_size - exception->offset);

        va_start(args, fmt);
        snprintf_ret = vsnprintf(exception->offset, remaining, fmt, args);
        va_end(args);

        if (snprintf_ret < 0 || snprintf_ret >= exception->buffer_size) {
            return -1;
        }
    }

    exception->offset += snprintf_ret;
    return 0;
}

// ReSharper disable once CppParameterMayBeConst
int orange_ucexception_vput(struct orange_ucexception * exception, const char * fmt, va_list args) {
    size_t remaining = (size_t)(exception->buffer + exception->buffer_size - exception->offset);
    int snprintf_ret = vsnprintf(exception->offset, remaining, fmt, args);
    if (snprintf_ret < 0) {
        return -1;
    }

    if (snprintf_ret >= exception->buffer_size) {
        if (orange_ucexception_check(exception, snprintf_ret) != 0) {
            return -1;
        }
        remaining = (size_t)(exception->buffer + exception->buffer_size - exception->offset);
        snprintf_ret = vsnprintf(exception->offset, remaining, fmt, args);
        if (snprintf_ret < 0 || snprintf_ret >= exception->buffer_size) {
            return -1;
        }
    }

    exception->offset += snprintf_ret;
    return 0;
}

static uint64_t base_10_lut[] = {
    10ull, 100ull, 1000ull, 10000ull, 100000ull, 1000000ull, 10000000ull,
    100000000ull, 1000000000ull, 10000000000ull, 100000000000ull, 1000000000000ull,
    10000000000000ull, 100000000000000ull, 1000000000000000ull, 10000000000000000ull,
    100000000000000000ull, 1000000000000000000ull, 10000000000000000000ull
};

static size_t _base_10_ascii_digits(uint64_t n) {
    size_t i = 0;
    for (; i < ARRAY_SIZE(base_10_lut); ++i) {
        if (n < base_10_lut[i]) {
            return i + 1;
        }
    }
    return i + 1;
}

static void _buffer_format_base10_ascii(struct orange_ucexception * stacktrace, uint64_t n, const size_t pad_to) {
    char * start = stacktrace->offset;

    while (n >= 100) {
        const uint64_t q = n / 100;
        const char * lut_pos = g_numeric_encoder_lut + (size_t)(n - q * 100) * 2;
        n = q;
        memcpy(stacktrace->offset, lut_pos, 2);
        stacktrace->offset += 2;
    }

    if (n < 10) {
        *(stacktrace->offset++) = (char)('0' + n);
    } else {
        const char * lut_pos = g_numeric_encoder_lut + (size_t)(n) * 2;
        memcpy(stacktrace->offset, lut_pos, 2);
        stacktrace->offset += 2;
    }

    size_t digits = (size_t)(stacktrace->offset - start);
    while (digits < pad_to) {
        *(stacktrace->offset++) = '0';
        digits++;
    }

    char * end = stacktrace->offset - 1;
    while (end > start) {
        const char tmp = *end;
        *(end--) = *start;
        *(start++) = tmp;
    }
}

static int _format_stacktrace(const uc_exception_t * e, const char * type, const struct orange_ucobject * plugin,
                              const char * method, struct orange_ucexception * stacktrace) {
    orange_ucexception_put(stacktrace, "%s Exception: %s\n", type, e->message != NULL ? e->message : "(no message)");
    orange_ucexception_put(stacktrace, "When calling method %s from object %s, loaded from plugin: %s\n\n", method, plugin->name, plugin->path);

    if (e->stacktrace == NULL || ucv_type(e->stacktrace) != UC_ARRAY) {
        orange_ucexception_put(stacktrace, "No stacktrace available.\n");
        return 0;
    }

    const size_t array_length = ucv_array_length(e->stacktrace);
    if (array_length == 0) {
        orange_ucexception_put(stacktrace, "No stacktrace available.\n");
        return 0;
    }
    const size_t digits = _base_10_ascii_digits(array_length);

    orange_ucexception_put(stacktrace, "Stacktrace:\n");
    for (size_t i = 0; i < array_length; ++i) {
        if (i > ORANGE_UCODE_MAX_STACKTRACE_DEPTH) {
            orange_ucexception_put(stacktrace, "[ ... Stacktrace entries #%zu to #%zu truncated ... ]\n", ORANGE_UCODE_MAX_STACKTRACE_DEPTH + 1, array_length);
            break;
        }

        uc_value_t * frame = ucv_array_get(e->stacktrace, i);
        if (ucv_type(frame) != UC_OBJECT) {
            continue;
        }

        uc_value_t * function_val = ucv_object_get(frame, "function", NULL);
        uc_value_t * filename_val = ucv_object_get(frame, "filename", NULL);
        uc_value_t * line_val = ucv_object_get(frame, "line", NULL);
        const uc_value_t * ctx_val = ucv_object_get(frame, "context", NULL);

        const char * function = function_val != NULL ? ucv_string_get(function_val) : "<anonymous>";
        const char * filename = filename_val != NULL ? ucv_string_get(filename_val) : "<unknown>";
        const int64_t line = line_val != NULL ? ucv_int64_get(line_val) : -1;
        const char * context = ctx_val != NULL ? ucv_string_get(context) : NULL;

        const char str1[] = "    #";
        const char str2[] = " in function ";
        const char str3[] = "() at ";
        const char str4[] = ":??\n";
        const char str5[] = "        - in context: ";

        const size_t static_len = sizeof(str1) + sizeof(str2) + sizeof(str3) + sizeof(str4) + sizeof(str5);
        const size_t filename_len = strlen(filename);
        const size_t function_len = strlen(function);
        const size_t context_len = context != NULL ? strlen(context) : 0;
        const size_t dyn_len = filename_len + function_len + context_len;
        const size_t max_decimal_len = 20 * 2;

        if (orange_ucexception_check(stacktrace, static_len + max_decimal_len + dyn_len) != 0) {
            return -1;
        }

        memcpy(stacktrace->offset, str1, sizeof(str1) - 1);
        stacktrace->offset += sizeof(str1) - 1;
        _buffer_format_base10_ascii(stacktrace, i, digits);

        memcpy(stacktrace->offset, str2, sizeof(str2) - 1);
        stacktrace->offset += sizeof(str2) - 1;
        memcpy(stacktrace->offset, function, function_len);
        stacktrace->offset += function_len;

        memcpy(stacktrace->offset, str3, sizeof(str3) - 1);
        stacktrace->offset += sizeof(str3) - 1;
        memcpy(stacktrace->offset, filename, filename_len);
        stacktrace->offset += filename_len;

        if (line > 0) {
            *(stacktrace->offset++) = ':';
            _buffer_format_base10_ascii(stacktrace, (uint64_t)(line), 0);
            *(stacktrace->offset++) = '\n';
        } else {
            memcpy(stacktrace->offset, str4, sizeof(str4) - 1);
            stacktrace->offset += sizeof(str4) - 1;
        }

        if (context != NULL) {
            memcpy(stacktrace->offset, str5, sizeof(str5) - 1);
            stacktrace->offset += sizeof(str5) - 1;
            memcpy(stacktrace->offset, context, context_len);
            stacktrace->offset += context_len;
        }
    }

    if (orange_ucexception_check(stacktrace, 1) != 0) {
        return -1;
    }
    *stacktrace->offset = '\0';

    return 0;
}

int orange_ucexception_get_stacktrace(const uc_vm_t * vm, struct orange_session * session,
                                      struct orange_blob * blob, const struct orange_ucobject * plugin,
                                      const char * type, const char * method) {

    struct orange_ucexception stacktrace = { 0 };
    if (orange_ucexception_init(&stacktrace, 1024) != 0) {
        ERROR("Failed to initialize stacktrace!\n");
        return -1;
    }
    if (_format_stacktrace(&vm->exception, type, plugin, method, &stacktrace) != 0) {
        orange_ucexception_free(&stacktrace);
        return -1;
    }
    ERROR(stacktrace.buffer);
    bool access = false;
    if (orange_session_access(session, "orange", "debug",
        "*", "r", &access) == 0 && access) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_CODE_INTERNAL_ERROR, stacktrace.buffer);
    } else {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INTERNAL_ERROR);
    }
    orange_ucexception_free(&stacktrace);
    return 0;
}

