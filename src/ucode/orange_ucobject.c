//
// Created by Riley J. Theriault (she/her) on 12/7/26.
// Email: rileyjtheriault@gmail.com
//

#include "orange_ucobject.h"

#include <errno.h>
#include <ucode/lib.h>
#include <ucode/compiler.h>

#include "orange_ucode.h"
#include "api/exec.h"
#include "api/iwinfo.h"
#include "api/uci.h"
#include "blobpack/orange_blob_json_enc.h"
#include "rpc/json_rpc.h"
#include "rpc/orange_session.h"
#include "utils/internal.h"

static uc_parse_config_t uc_config = {
    .strict_declarations = false,
    .lstrip_blocks = true,
    .trim_blocks = true,
    .raw_mode = true
};

static void _publish_apis(uc_vm_t * vm) {
    orange_ucode_publish_uci_api(vm);
    orange_ucode_publish_exec_api(vm);
#ifdef ORANGE_WITH_IWINFO
    orange_ucode_publish_iwinfo_api(vm);
#endif
}

static void _set_session_ptr(uc_vm_t * vm, struct orange_session * session) {
    uc_value_t * scope = uc_vm_scope_get(vm);
    if (ucv_type(scope) != UC_OBJECT) {
        ERROR("ucode scope is not an object!\n");
        return;
    }

    ucv_object_add(scope, "_orangerpcd_session_ptr", ucv_int64_new((int64_t)(uintptr_t)(session)));
}

struct orange_ucstacktrace {
    char * buffer;
    size_t buffer_size;
    char * offset;
};

static int _stacktrace_check(struct orange_ucstacktrace * stacktrace, const size_t n) {
    if (stacktrace->offset + n + 32 >= stacktrace->buffer + stacktrace->buffer_size) {
        const size_t new_size = (stacktrace->buffer_size + n) << 1;
        const size_t offset_idx = (size_t)(stacktrace->offset - stacktrace->buffer);
        char * new_buffer = realloc(stacktrace->buffer, new_size);
        if (new_buffer == NULL) {
            return -1;
        }
        stacktrace->buffer = new_buffer;
        stacktrace->buffer_size = new_size;
        stacktrace->offset = stacktrace->buffer + offset_idx;
    }
    return 0;
}

static int _stacktrace_put(struct orange_ucstacktrace * stacktrace, const char * fmt, ...) {
    va_list args;
    va_start(args, fmt);
    size_t remaining = (size_t)(stacktrace->buffer + stacktrace->buffer_size - stacktrace->offset);
    int snprintf_ret = vsnprintf(stacktrace->offset, remaining, fmt, args);
    va_end(args);

    if (snprintf_ret < 0) {
        return -1;
    }

    if (snprintf_ret >= stacktrace->buffer_size) {
        if (_stacktrace_check(stacktrace, snprintf_ret) != 0) {
            return -1;
        }
        remaining = (size_t)(stacktrace->buffer + stacktrace->buffer_size - stacktrace->offset);

        va_start(args, fmt);
        snprintf_ret = vsnprintf(stacktrace->offset, remaining, fmt, args);
        va_end(args);

        if (snprintf_ret < 0 || snprintf_ret >= stacktrace->buffer_size) {
            return -1;
        }
    }

    stacktrace->offset += snprintf_ret;
    return 0;
}

static size_t _base_10_ascii_digits(size_t n) {
    size_t digits = 1;
    while (n >= 10) {
        digits++;
        n /= 10;
    }
    return digits;
}

static int _stacktrace_format_base10_ascii(struct orange_ucstacktrace * stacktrace, uint64_t n, const size_t pad_to) {
    if (_stacktrace_check(stacktrace, n) != 0) {
        return -1;
    }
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

    return 0;
}

static int _format_stacktrace(const uc_exception_t * e, const char * type, const struct orange_ucobject * plugin,
                              const char * method, char ** out) {
    struct orange_ucstacktrace stacktrace = { 0 };
    stacktrace.buffer_size = 1024;
    stacktrace.buffer = calloc(1, stacktrace.buffer_size);
    if (stacktrace.buffer == NULL) {
        return -1;
    }
    stacktrace.offset = stacktrace.buffer;

    _stacktrace_put(&stacktrace, "%s Exception: %s\n", type, e->message != NULL ? e->message : "(no message)");
    _stacktrace_put(&stacktrace, "When calling method %s from object %s, loaded from plugin: %s\n\n", plugin->name, method, plugin->path);

    if (e->stacktrace == NULL || ucv_type(e->stacktrace) != UC_ARRAY) {
        _stacktrace_put(&stacktrace, "No stacktrace available.\n");
        return 0;
    }

    const size_t array_length = ucv_array_length(e->stacktrace);
    if (array_length == 0) {
        _stacktrace_put(&stacktrace, "No stacktrace available.\n");
        return 0;
    }
    const size_t digits = _base_10_ascii_digits(array_length);

    _stacktrace_put(&stacktrace, "Stacktrace:\n");

    for (size_t i = 0; i < array_length; ++i) {
        if (i > ORANGE_UCODE_MAX_STACKTRACE_DEPTH) {
            _stacktrace_put(&stacktrace, "[ ... Stacktrace entries #%zu to #%zu truncated ... ]\n", ORANGE_UCODE_MAX_STACKTRACE_DEPTH + 1, array_length);
            break;
        }

        uc_value_t * frame = ucv_array_get(e->stacktrace, i);
        if (ucv_type(frame) != UC_OBJECT) {
            continue;
        }

        uc_value_t * function_val = ucv_object_get(frame, "function", NULL);
        uc_value_t * filename_val = ucv_object_get(frame, "filename", NULL);
        uc_value_t * line_val = ucv_object_get(frame, "line", NULL);
        uc_value_t * ctx_val = ucv_object_get(frame, "context", NULL);

        const char * function = function_val != NULL ? ucv_string_get(function_val) : "<anonymous>";
        const char * filename = filename_val != NULL ? ucv_string_get(filename_val) : "<unknown>";
        const int64_t line = line_val != NULL ? ucv_int64_get(line_val) : -1;

        {
            const char * str = "    #";
            if (_stacktrace_check(&stacktrace, 5) != 0) {
                return -1;
            }
            memcpy(stacktrace.offset, str, 5);
            stacktrace.offset += 5;
        }

        if (_stacktrace_format_base10_ascii(&stacktrace, i, digits) != 0) {
            return -1;
        }

        {
            const char * str = " in function ";
            if (_stacktrace_check(&stacktrace, 13) != 0) {
                return -1;
            }
            memcpy(stacktrace.offset, str, 13);
            stacktrace.offset += 13;
        }

        const size_t function_len = strlen(function);
        if (_stacktrace_check(&stacktrace, function_len) != 0) {
            return -1;
        }
        memcpy(stacktrace.offset, function, function_len);
        stacktrace.offset += function_len;

        {
            const char * str = "() at ";
            if (_stacktrace_check(&stacktrace, 6) != 0) {
                return -1;
            }
            memcpy(stacktrace.offset, str, 6);
            stacktrace.offset += 6;
        }

        const size_t filename_len = strlen(filename);
        if (_stacktrace_check(&stacktrace, filename_len + 3) != 0) {
            return -1;
        }
        memcpy(stacktrace.offset, filename, filename_len);
        stacktrace.offset += filename_len;
        *(stacktrace.offset++) = ':';

        if (line > 0) {
            if (_stacktrace_format_base10_ascii(&stacktrace, line, 0) != 0) {
                return -1;
            }
        } else {
            *(stacktrace.offset++) = '?';
            *(stacktrace.offset++) = '?';
        }

        if (_stacktrace_check(&stacktrace, 1) != 0) {
            return -1;
        }
        *(stacktrace.offset++) = '\n';
    }

    if (_stacktrace_check(&stacktrace, 1) != 0) {
        return -1;
    }
    *stacktrace.offset = '\0';

    *out = stacktrace.buffer;
    return 0;
}

static int _get_stacktrace(const uc_vm_t * vm, struct orange_session * session,
                           struct orange_blob * blob, const struct orange_ucobject * plugin,
                           const char * type, const char * method) {
    char * stacktrace = NULL;
    if (_format_stacktrace(&vm->exception, type, plugin, method, &stacktrace) != 0) {
        return -1;
    }
    ERROR(stacktrace);
    bool access = false;
    if (orange_session_access(session, "orange", "debug",
        "*", "r", &access) == 0 && access) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_CODE_INTERNAL_ERROR, stacktrace);
    } else {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INTERNAL_ERROR);
    }
    free(stacktrace);
    return 0;
}

static bool _cmp_method_name(const void * left, const void * right) {
    const struct orange_string * left_str = (const struct orange_string *)(left);
    const struct orange_string * right_str = (const struct orange_string *)(right);

    if (left_str->len != right_str->len) {
        return false;
    }

    return strcmp(left_str->ptr, right_str->ptr) == 0;
}

static uint64_t _hash_method_name(const void * key) {
    const struct orange_string * key_str = (const struct orange_string *)(key);
    return noncryptographic_hash(key_str->ptr, key_str->len);
}

int orange_ucobject_init(struct orange_ucobject * self, char * name) {
    uc_vm_init(&self->vm, &uc_config);
    uc_stdlib_load(uc_vm_scope_get(&self->vm));

    _publish_apis(&self->vm);

    if (pthread_mutex_init(&self->lock, NULL) != 0) {
        return -1;
    }

    if (orange_hashmap_init(&self->functions, sizeof(struct orange_string), sizeof(struct orange_ucfunction),
        _cmp_method_name, _hash_method_name) != 0) {
        return -1;
    }

    self->name = name;

    return 0;
}

int orange_ucobject_load(struct orange_ucobject * self, const char * file, struct orange_blob * signatures) {
    pthread_mutex_lock(&self->lock);

    self->path = strdup(file);
    if (self->path == NULL) {
        ERROR("Failed to strdup plugin path!\n");
        goto error;
    }

    uc_source_t * source = uc_source_new_file(file);
    if (source == NULL) {
        ERROR("Failed to load ucode plugin source file: %s!\n", file);
        goto error;
    }

    char * syntax_error = NULL;
    uc_program_t * program = uc_compile(&uc_config, source, &syntax_error);
    uc_source_put(source);

    if (program == NULL) {
        ERROR("Failed to compile plugin %s! Error: %s\n", file, syntax_error != NULL ? syntax_error : "unknown error");
        free(syntax_error);
        goto error;
    }
    free(syntax_error);

    uc_value_t * ret = NULL;
    const int rc = uc_vm_execute(&self->vm, program, &ret);
    uc_program_put(program);

    if (rc != 0 || ucv_type(ret) != UC_OBJECT) {
        ERROR("Plugin %s did not return an object! (rc=%i)\n", file, rc);
        ucv_put(ret);
        goto error;
    }

    ucv_put(self->exports);
    self->exports = ucv_get(ret);
    ucv_put(ret);

    orange_blob_offset_t method_table = ORANGE_BLOB_INVALID_OFFSET;
    if (signatures != NULL) {
        orange_blob_put_string(signatures, self->name);
        method_table = orange_blob_open_table(signatures);
    }

    ucv_object_foreach(self->exports, k, v) {
        if (ucv_type(v) != UC_OBJECT) {
            ERROR("Plugin %s did not return an object for method %s!\n", file, k);
            goto error;
        }

        const struct orange_string method_name = { .ptr = strdup(k), .len = strlen(k) };
        if (method_name.ptr == NULL) {
            ERROR("Failed to strdup method name!\n");
            goto error;
        }

        size_t method_idx = 0;
        if (orange_hashmap_emplace(&self->functions, &method_name, NULL, &method_idx) != 0) {
            ERROR("Failed to add method %s to map!\n", k);
            goto error;
        }

        struct orange_ucfunction * function = orange_hashmap_get_index_value(&self->functions, method_idx, struct orange_ucfunction);

        function->name = method_name.ptr;
        function->function = ucv_object_get(v, "call", NULL);
        if (function->function == NULL || !ucv_is_callable(function->function)) {
            ERROR("Method %s loaded from plugin %s does not have an object with a callable 'call' member.\n", k, file);
            goto error;
        }

        uc_value_t * policy = ucv_object_get(v, "policy", NULL);
        if (ucv_type(policy) != UC_OBJECT) {
            ERROR("Method %s loaded from plugin %s does not have an object with a 'policy' object member.\n", k, file);
            goto error;
        }

        function->policy_size = 0;
        ucv_object_foreach(policy, t_arg_name, t_arg_type) {
            function->policy_size++;
        }

        function->policy = calloc(function->policy_size, sizeof(struct orange_ucpolicy));
        if (function->policy == NULL) {
            ERROR("Failed to allocate policy for method %s loaded from plugin %s!\n", k, file);
            goto error;
        }

        size_t i = 0;
        ucv_object_foreach(policy, arg_name, arg_type) {
            if (ucv_type(arg_type) != UC_STRING) {
                ERROR("Failed to load signature for method %s loaded from plugin %s:\n    Type of signature for agument '%s' is %s, expected string.\n", k, file, arg_name, ucv_typename(arg_type));
                goto error;
            }

            function->policy[i].name = strdup(arg_name);
            if (function->policy[i].name == NULL) {
                ERROR("Failed to strdup method name for argument %s for method %s loaded from plugin %s!\n", arg_name, k, file);
                goto error;
            }

            const char * type_str = ucv_string_get(arg_type);
            if (type_str == NULL) {
                ERROR("Failed to load signature for method %s loaded from plugin %s:\n    Signature argument '%s' is null, expected string.\n", k, file, arg_name);
                goto error;
            }
            const size_t type_str_len = strlen(type_str);
            if (type_str_len < 1) {
                ERROR("Failed to load signature for method %s loaded from plugin %s:\n    No typename for argument '%s'.\n    Accepted types: s, i, d, b, a, o.\n    Accepted modifiers: appending (o) or (O) makes the argument optional.\n", k, file, arg_name);
                goto error;
            }

            switch (*type_str) {
                case 'S':
                case 's': {
                    function->policy[i].type = UC_STRING;
                    break;
                }
                case 'I':
                case 'i': {
                    function->policy[i].type = UC_INTEGER;
                    break;
                }
                case 'D':
                case 'd': {
                    function->policy[i].type = UC_DOUBLE;
                    break;
                }
                case 'B':
                case 'b': {
                    function->policy[i].type = UC_BOOLEAN;
                    break;
                }
                case 'A':
                case 'a': {
                    function->policy[i].type = UC_ARRAY;
                    break;
                }
                case 'O':
                case 'o': {
                    function->policy[i].type = UC_OBJECT;
                    break;
                }
                default: {
                    ERROR("Failed to load signature for method %s loaded from plugin %s:\n    Unknown type '%s' for argument '%s'.\n    Accepted types: s, i, d, b, a, o.\n    Accepted modifiers: appending (o) or (O) makes the argument optional.\n", k, file, type_str, arg_name);
                    goto error;
                }
            }

            if (type_str_len == 1) {
                function->policy[i].flags = ORANGE_UCPOLICY_REQUIRED;
                i++;
                continue;
            }

            if (type_str_len >= 4 && type_str[1] == '(' && (type_str[2] == 'o' || type_str[2] == 'O') && type_str[3] == ')') {
                function->policy[i].flags = ORANGE_UCPOLICY_REQUIRED;
                i++;
                continue;
            }

            ERROR("Failed to load signature for method %s loaded from plugin %s:\n    Unknown type '%s' for argument '%s'.\n    Accepted types: s, i, d, b, a, o.\n    Accepted modifiers: appending (o) or (O) makes the argument optional.\n", k, file, type_str, arg_name);
            goto error;
        }

        if (signatures != NULL) {
            orange_blob_put_string(signatures, k);
            const orange_blob_offset_t m = orange_blob_open_array(signatures);
            orange_blob_close_array(signatures, m);
        }
    }

    if (signatures != NULL) {
        orange_blob_close_table(signatures, method_table);
    }

    pthread_mutex_unlock(&self->lock);
    return 0;

error:
    pthread_mutex_unlock(&self->lock);
    return -1;
}

int orange_ucobject_call(struct orange_ucobject * self, struct orange_session * session, const char * method,
                         const struct orange_blob_field * arg_table, struct orange_blob * blob) {
    pthread_mutex_lock(&self->lock);

    uc_vm_t * vm = &self->vm;

    _set_session_ptr(vm, session);

    const struct orange_string method_str = { .ptr = (char *)(method), .len = strlen(method) };

    size_t function_idx = 0;
    if (orange_hashmap_find(&self->functions, &method_str, &function_idx) != 0) {
        ERROR("Cannot call %s on %s: method not found!!\n", method, self->name);
        orange_blob_add_jsonrpc_error(blob, -1, "Cannot call %s on %s: method not found!", method, self->name);
        goto fail;
    }

    const struct orange_ucfunction * function = orange_hashmap_get_index_value(&self->functions, function_idx, struct orange_ucfunction);

    uc_value_t * args = NULL;
    if (orange_ucode_blob_field_to_ucv(vm, arg_table, &args) != 0) {
        ERROR("Failed to convert blob arguments to ucode arguments!\n");
        orange_blob_add_jsonrpc_error(blob, -1, "Failed to convert blob arguments to ucode arguments!");
        goto fail;
    }

    if (orange_ucode_check_policy(method, self->name, args, blob, session, function->policy, function->policy_size) != 0) {
        goto fail;
    }

    uc_vm_stack_push(vm, ucv_get(function->function));
    uc_vm_stack_push(vm, args);

    switch (uc_vm_call(vm, false, 1)) {
        case EXCEPTION_NONE: {
            orange_blob_put_string(blob, "result");
            uc_value_t * res = uc_vm_stack_pop(vm);
            switch (ucv_type(res)) {
                case UC_INTEGER: {
                    const orange_blob_offset_t t = orange_blob_open_table(blob);
                    orange_blob_put_string(blob, "status");
                    orange_blob_put_int(blob, ucv_int64_get(res));
                    orange_blob_close_table(blob, t);
                    break;
                }
                case UC_BOOLEAN: {
                    const orange_blob_offset_t t = orange_blob_open_table(blob);
                    orange_blob_put_string(blob, "success");
                    orange_blob_put_bool(blob, ucv_boolean_get(res));
                    orange_blob_close_table(blob, t);
                    break;
                }
                case UC_STRING: {
                    const orange_blob_offset_t t = orange_blob_open_table(blob);
                    orange_blob_put_string(blob, "str");
                    orange_blob_put_string(blob, ucv_string_get(res));
                    orange_blob_close_table(blob, t);
                    break;
                }
                case UC_DOUBLE: {
                    const orange_blob_offset_t t = orange_blob_open_table(blob);
                    orange_blob_put_string(blob, "value");
                    orange_blob_put_f64(blob, ucv_double_get(res));
                    orange_blob_close_table(blob, t);
                    break;
                }
                case UC_ARRAY: {
                    const orange_blob_offset_t t = orange_blob_open_table(blob);
                    orange_blob_put_string(blob, "values");
                    orange_ucode_ucv_to_blob(res, blob);
                    orange_blob_close_table(blob, t);
                    break;
                }
                case UC_OBJECT: {
                    if (orange_ucode_ucv_to_blob(res, blob) != 0) {
                        orange_blob_free(blob);
                        orange_blob_init(blob, 0);
                        pthread_mutex_unlock(&self->lock);
                        return -1;
                    }
                    break;
                }
                default: {
                    const orange_blob_offset_t t = orange_blob_open_table(blob);
                    orange_blob_close_table(blob, t);
                    break;
                }
            }
            ucv_put(res);
            break;
        }
        case EXCEPTION_SYNTAX: {
            if (_get_stacktrace(vm, session, blob, self, "Syntax", method) != 0) {
                goto fail;
            }
            break;
        }
        case EXCEPTION_RUNTIME: {
            if (_get_stacktrace(vm, session, blob, self, "Runtime", method) != 0) {
                goto fail;
            }
            break;
        }
        case EXCEPTION_TYPE: {
            if (_get_stacktrace(vm, session, blob, self, "Type", method) != 0) {
                goto fail;
            }
            break;
        }
        case EXCEPTION_REFERENCE: {
            if (_get_stacktrace(vm, session, blob, self, "Reference", method) != 0) {
                goto fail;
            }
            break;
        }
        case EXCEPTION_USER: {
            if (_get_stacktrace(vm, session, blob, self, "Implementation", method) != 0) {
                goto fail;
            }
            break;
        }
        case EXCEPTION_EXIT: {
            const orange_blob_offset_t t = orange_blob_open_table(blob);
            orange_blob_put_string(blob, "status");
            orange_blob_put_int(blob, vm->arg.s32);
            orange_blob_close_table(blob, t);
            break;
        }
    }

    pthread_mutex_unlock(&self->lock);
    return 0;
fail:
    pthread_mutex_unlock(&self->lock);
    return 1;
}

void orange_ucobject_free(struct orange_ucobject * self) {
    if (self == NULL) {
        return;
    }
    pthread_mutex_lock(&self->lock);
    if (self->exports != NULL) {
        ucv_put(self->exports);
        self->exports = NULL;
    }

    orange_hashmap_for_each_not_empty(&self->functions) {
        struct orange_ucfunction * function = orange_hashmap_get_index_value(&self->functions, i, struct orange_ucfunction);
        free(function->name);
        function->name = NULL;
        if (function->policy != NULL) {
            for (size_t p = 0; p < function->policy_size; ++p) {
                free((char *)(function->policy[p].name));
            }
        }
        free(function->policy);
        function->policy = NULL;
    }

    uc_vm_free(&self->vm);

    free(self->name);
    self->name = NULL;

    free(self->path);
    self->path = NULL;
    
    pthread_mutex_unlock(&self->lock);
    pthread_mutex_destroy(&self->lock);
}