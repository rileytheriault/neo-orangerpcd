//
// Created by Riley J. Theriault (she/her) on 12/9/26.
// Email: rileyjtheriault@gmail.com
//

#include "orange_ucpolicy.h"

#include <ucode/lib.h>

#include "rpc/json_rpc.h"
#include "rpc/orange_session.h"

#include "utils/internal.h"

#include "ucode/orange_ucexception.h"

#include "blobpack/orange_blob.h"

static const char * _type_to_str(const uc_type_t type) {
    switch (type) {
        case UC_NULL: return "null";
        case UC_INTEGER: return "integer";
        case UC_BOOLEAN: return "boolean";
        case UC_STRING: return "string";
        case UC_DOUBLE: return "double";
        case UC_ARRAY: return "array";
        case UC_OBJECT: return "object";
        default: return "unknown";
    }
}

static void _exception_append_type_str(struct orange_ucexception * exception, const uc_type_t type) {
    switch (type) {
        case UC_NULL: {
            const char str[] = "null";
            memcpy(exception->offset, str, sizeof(str) - 1);
            exception->offset += sizeof(str) - 1;
            break;
        }
        case UC_INTEGER: {
            const char str[] = "integer";
            memcpy(exception->offset, str, sizeof(str) - 1);
            exception->offset += sizeof(str) - 1;
            break;
        }
        case UC_BOOLEAN: {
            const char str[] = "boolean";
            memcpy(exception->offset, str, sizeof(str) - 1);
            exception->offset += sizeof(str) - 1;
            break;
        }
        case UC_STRING: {
            const char str[] = "string";
            memcpy(exception->offset, str, sizeof(str) - 1);
            exception->offset += sizeof(str) - 1;
            break;
        }
        case UC_DOUBLE: {
            const char str[] = "double";
            memcpy(exception->offset, str, sizeof(str) - 1);
            exception->offset += sizeof(str) - 1;
            break;
        }
        case UC_ARRAY: {
            const char str[] = "array";
            memcpy(exception->offset, str, sizeof(str) - 1);
            exception->offset += sizeof(str) - 1;
            break;
        }
        case UC_OBJECT: {
            const char str[] = "object";
            memcpy(exception->offset, str, sizeof(str) - 1);
            exception->offset += sizeof(str) - 1;
            break;
        }
        default: {
            const char str[] = "<unknown type>";
            memcpy(exception->offset, str, sizeof(str) - 1);
            exception->offset += sizeof(str) - 1;
            break;
        }
    }
}

static int _get_signature(struct orange_ucexception * exception, const struct orange_string * fname,
                          const struct orange_ucpolicy * policy, const size_t policy_size) {
    if (orange_ucexception_check(exception, 0x100 + fname->len) != 0) {
        return -1;
    }
    memcpy(exception->offset, fname->ptr, fname->len);
    exception->offset += fname->len;
    if (policy != NULL && policy_size > 0) {
        *(exception->offset++) = '(';
    } else {
        const char str[] = "()";
        memcpy(exception->offset, str, sizeof(str) - 1);
        exception->offset += sizeof(str) - 1;
        return 0;
    }

    size_t i = 0;
    for (; i < policy_size - 1; ++i) {
        if (policy[i].name != NULL) {
            const size_t name_len = strlen(policy[i].name);
            if (orange_ucexception_check(exception, 0x80 + name_len) != 0) {
                return -1;
            }
            _exception_append_type_str(exception, policy[i].type);
            *(exception->offset++) = ' ';
            memcpy(exception->offset, policy[i].name, name_len);
            exception->offset += name_len;
            if (policy[i].flags & ORANGE_UCPOLICY_OPTIONAL) {
                *(exception->offset++) = '?';
            }
            const char str[] = ", ";
            memcpy(exception->offset, str, sizeof(str) - 1);
            exception->offset += sizeof(str) - 1;
        } else {
            if (orange_ucexception_check(exception, 0x80) != 0) {
                return -1;
            }
            _exception_append_type_str(exception, policy[i].type);
            const char str[] = ", ";
            memcpy(exception->offset, str, sizeof(str) - 1);
            exception->offset += sizeof(str) - 1;
        }
    }

    if (i < policy_size) {
        if (policy[i].name != NULL) {
            const size_t name_len = strlen(policy[i].name);
            if (orange_ucexception_check(exception, 0x80 + name_len) != 0) {
                return -1;
            }
            _exception_append_type_str(exception, policy[i].type);
            *(exception->offset++) = ' ';
            memcpy(exception->offset, policy[i].name, name_len);
            exception->offset += name_len;
            *(exception->offset++) = ')';
        } else {
            if (orange_ucexception_check(exception, 0x80) != 0) {
                return -1;
            }
            _exception_append_type_str(exception, policy[i].type);
            *(exception->offset++) = ')';
        }
    }

    return 0;
}

static int _get_given_args(struct orange_ucexception * exception, const struct orange_string * fname,
                           uc_vm_t * vm, const size_t nargs) {
    if (orange_ucexception_check(exception, 0x100 + fname->len) != 0) {
        return -1;
    }
    memcpy(exception->offset, fname->ptr, fname->len);
    exception->offset += fname->len;
    if (nargs != 0) {
        *(exception->offset++) = '(';
    } else {
        const char str[] = "()";
        memcpy(exception->offset, str, sizeof(str) - 1);
        exception->offset += sizeof(str) - 1;
        return 0;
    }

    size_t i = 0;
    for (; i < nargs - 1; ++i) {
        if (orange_ucexception_check(exception, 0x80) != 0) {
            return -1;
        }
        uc_value_t * arg = uc_fn_arg(i);
        _exception_append_type_str(exception, ucv_type(arg));
        const char str[] = ", ";
        memcpy(exception->offset, str, sizeof(str) - 1);
        exception->offset += sizeof(str) - 1;
    }

    if (i < nargs) {
        if (orange_ucexception_check(exception, 0x80) != 0) {
            return -1;
        }
        uc_value_t * arg = uc_fn_arg(i);
        _exception_append_type_str(exception, ucv_type(arg));
        *(exception->offset++) = ')';
    }

    return 0;
}

static int _ucode_api_error(const char * fname, uc_vm_t * vm, const size_t nargs, const struct orange_ucpolicy * policy,
                            const size_t policy_size, const uc_exception_type_t type, const char * error, ...) {
    struct orange_ucexception exception = { 0 };
    if (orange_ucexception_init(&exception, 2048) != 0) {
        return -1;
    }
    {
        const char str[] = "ucode C API Error:\n    ";
        memcpy(exception.offset, str, sizeof(str) - 1);
        exception.offset += sizeof(str) - 1;
    }

    va_list va_arg_list;
    va_start(va_arg_list, error);
    orange_ucexception_vput(&exception, error, va_arg_list);
    va_end(va_arg_list);

    {
        const char str[] = "\n        Expected: ";
        if (orange_ucexception_check(&exception, sizeof(str)) != 0) {
            goto error;
        }
        memcpy(exception.offset, str, sizeof(str) - 1);
        exception.offset += sizeof(str) - 1;
    }

    const struct orange_string fname_str = { .ptr = (char *)(fname), .len = strlen(fname) };
    if (_get_signature(&exception, &fname_str, policy, policy_size) != 0) {
        goto error;
    }

    {
        const char str[] = "\n        Got: ";
        if (orange_ucexception_check(&exception, sizeof(str)) != 0) {
            goto error;
        }
        memcpy(exception.offset, str, sizeof(str) - 1);
        exception.offset += sizeof(str) - 1;
    }

    if (_get_given_args(&exception, &fname_str, vm, nargs) != 0) {
        goto error;
    }

    {
        const char str[] = "\n";
        if (orange_ucexception_check(&exception, sizeof(str)) != 0) {
            goto error;
        }
        memcpy(exception.offset, str, sizeof(str));
        exception.offset += sizeof(str);
    }

    ERROR("%s", exception.buffer);
    uc_vm_raise_exception(vm, type, "%s", exception.buffer);

    orange_ucexception_free(&exception);
    return 0;
error:
    orange_ucexception_free(&exception);
    return -1;
}

int orange_ucpolicy_check_args(const char * fname, uc_vm_t * vm, const size_t nargs,
                            struct orange_ucpolicy * policy, const size_t policy_size) {
    if (nargs > policy_size) {
        _ucode_api_error(fname, vm, nargs, policy, policy_size, EXCEPTION_SYNTAX, "Too many arguments to %s(). Expected %zu, got %zu.", fname, policy_size, nargs);
        return -1;
    }

    if (policy == NULL) {
        return 0;
    }

    size_t policy_idx = 0;
    while (policy_idx < policy_size) {
        if (policy_idx >= nargs) {
            goto check_optional;
        }

        uc_value_t * arg = uc_fn_arg(policy_idx);

        if (ucv_type(arg) != policy[policy_idx].type) {
            _ucode_api_error(fname, vm, nargs, policy, policy_size, EXCEPTION_TYPE,
                "Expected %s for argument #%zu to API function %s(). Got %s.",
                _type_to_str(policy[policy_idx].type), policy_idx + 1, fname, ucv_typename(arg));
            return -1;
        }

        policy[policy_idx].value = arg;
        policy_idx++;
    }

    return 0;

check_optional:
    while (policy_idx < policy_size) {
        if (policy[policy_idx].flags & ORANGE_UCPOLICY_REQUIRED) {
            _ucode_api_error(fname, vm, nargs, policy, policy_size, EXCEPTION_TYPE,
                "Required argument #%zu to API function %s() missing.",
                policy_idx + 1, fname);
            return -1;
        }

        if (policy[policy_idx].flags & ORANGE_UCPOLICY_OPTIONAL) {
            policy[policy_idx].value = NULL;
            policy_idx++;
            continue;
        }

        _ucode_api_error(fname, vm, nargs, policy, policy_size, EXCEPTION_TYPE,
                "Invalid flags for policy #%zu for API function %s().",
                policy_idx + 1, fname);
        return -1;
    }

    return 0;
}

static int _get_plugin_signature(struct orange_ucexception * exception, const struct orange_string * fname,
                                 const struct orange_ucpolicy * policy, const size_t policy_size) {
    if (orange_ucexception_check(exception, 0x100 + fname->len) != 0) {
        return -1;
    }
    memcpy(exception->offset, fname->ptr, fname->len);
    exception->offset += fname->len;
    if (policy != NULL && policy_size > 0) {
        const char str[] = " { ";
        memcpy(exception->offset, str, sizeof(str) - 1);
        exception->offset += sizeof(str) - 1;
    } else {
        const char str[] = " { }";
        memcpy(exception->offset, str, sizeof(str) - 1);
        exception->offset += sizeof(str) - 1;
        return 0;
    }

    size_t i = 0;
    for (; i < policy_size - 1; ++i) {
        if (policy[i].name != NULL) {
            const size_t name_len = strlen(policy[i].name);
            if (orange_ucexception_check(exception, 0x80 + name_len) != 0) {
                return -1;
            }
            memcpy(exception->offset, policy[i].name, name_len);
            exception->offset += name_len;
            if (policy[i].flags & ORANGE_UCPOLICY_OPTIONAL) {
                *(exception->offset++) = '?';
            }
            {
                const char str[] = ": ";
                memcpy(exception->offset, str, sizeof(str) - 1);
                exception->offset += sizeof(str) - 1;
            }
            _exception_append_type_str(exception, policy[i].type);
            {
                const char str[] = ", ";
                memcpy(exception->offset, str, sizeof(str) - 1);
                exception->offset += sizeof(str) - 1;
            }
        } else {
            if (orange_ucexception_check(exception, 0x80) != 0) {
                return -1;
            }
            {
                const char str[] = "<null>";
                memcpy(exception->offset, str, sizeof(str) - 1);
                exception->offset += sizeof(str) - 1;
            }
            if (policy[i].flags & ORANGE_UCPOLICY_OPTIONAL) {
                *(exception->offset++) = '?';
            }
            {
                const char str[] = ": ";
                memcpy(exception->offset, str, sizeof(str) - 1);
                exception->offset += sizeof(str) - 1;
            }
            _exception_append_type_str(exception, policy[i].type);
            {
                const char str[] = ", ";
                memcpy(exception->offset, str, sizeof(str) - 1);
                exception->offset += sizeof(str) - 1;
            }
        }
    }

    if (i < policy_size) {
        if (policy[i].name != NULL) {
            const size_t name_len = strlen(policy[i].name);
            if (orange_ucexception_check(exception, 0x80 + name_len) != 0) {
                return -1;
            }
            memcpy(exception->offset, policy[i].name, name_len);
            exception->offset += name_len;
            if (policy[i].flags & ORANGE_UCPOLICY_OPTIONAL) {
                *(exception->offset++) = '?';
            }
            {
                const char str[] = ": ";
                memcpy(exception->offset, str, sizeof(str) - 1);
                exception->offset += sizeof(str) - 1;
            }
            _exception_append_type_str(exception, policy[i].type);
            {
                const char str[] = " }";
                memcpy(exception->offset, str, sizeof(str) - 1);
                exception->offset += sizeof(str) - 1;
            }
        } else {
            if (orange_ucexception_check(exception, 0x80) != 0) {
                return -1;
            }
            {
                const char str[] = "<null>";
                memcpy(exception->offset, str, sizeof(str) - 1);
                exception->offset += sizeof(str) - 1;
            }
            if (policy[i].flags & ORANGE_UCPOLICY_OPTIONAL) {
                *(exception->offset++) = '?';
            }
            {
                const char str[] = ": ";
                memcpy(exception->offset, str, sizeof(str) - 1);
                exception->offset += sizeof(str) - 1;
            }
            _exception_append_type_str(exception, policy[i].type);
            {
                const char str[] = " }";
                memcpy(exception->offset, str, sizeof(str) - 1);
                exception->offset += sizeof(str) - 1;
            }
        }
    }

    return 0;
}

static int _ucode_blob_add_invalid_args_error(const char * fname, uc_value_t * args,
                                              const struct orange_ucpolicy * policy, const size_t policy_size,
                                              struct orange_blob * blob, struct orange_session * session,
                                              const char * error, ...) {
    struct orange_ucexception exception = { 0 };
    bool debug_access = false;
    if (orange_session_access(session, "orange", "debug", "*", "r", &debug_access) == 0 && debug_access) {
        if (orange_ucexception_init(&exception, 1024) != 0) {
            orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
            return 0;
        }

        {
            const char str[] = "ucode RPC Error:\n    ";
            if (orange_ucexception_check(&exception, sizeof(str)) != 0) {
                goto fallback;
            }
            memcpy(exception.offset, str, sizeof(str) - 1);
            exception.offset += sizeof(str) - 1;
        }

        va_list va_list_args;
        va_start(va_list_args, error);
        if (orange_ucexception_vput(&exception, error, va_list_args) != 0) {
            va_end(va_list_args);
            goto fallback;
        }
        va_end(va_list_args);

        {
            const char str[] = "\n        Expected: ";
            if (orange_ucexception_check(&exception, sizeof(str)) != 0) {
                goto fallback;
            }
            memcpy(exception.offset, str, sizeof(str) - 1);
            exception.offset += sizeof(str) - 1;
        }

        const struct orange_string fname_str = { .ptr = (char *)(fname), .len = strlen(fname) };
        if (_get_plugin_signature(&exception, &fname_str, policy, policy_size) != 0) {
            goto fallback;
        }

        {
            const char str1[] = "\n        Got: ";
            const char str2[] = " { ";
            if (orange_ucexception_check(&exception, sizeof(str1) + sizeof(str2) + fname_str.len + 1) != 0) {
                goto fallback;
            }
            memcpy(exception.offset, str1, sizeof(str1) - 1);
            exception.offset += sizeof(str1) - 1;
            memcpy(exception.offset, fname, fname_str.len);
            exception.offset += fname_str.len;
            memcpy(exception.offset, str2, sizeof(str2) - 1);
            exception.offset += sizeof(str2) - 1;
        }

        size_t i = 0;
        ucv_object_foreach(args, k, v) {
            if (i >= 20) {
                const char str[] = " [ ... Arguments after #20 truncated ... ] ";
                if (orange_ucexception_check(&exception, sizeof(str)) != 0) {
                    goto fallback;
                }
                memcpy(exception.offset, str, sizeof(str) - 1);
                exception.offset += sizeof(str) - 1;
                break;
            }

            if (orange_ucexception_check(&exception, 0x200) != 0) {
                goto fallback;
            }

            if (i > 0) {
                const char str[] = ", ";
                memcpy(exception.offset, str, sizeof(str) - 1);
                exception.offset += sizeof(str) - 1;
            }

            const size_t key_len = strlen(k);
            if (key_len > 20) {
                memcpy(exception.offset, k, 20);
                exception.offset += 20;
                const char str[] = "...<truncated>...";
                memcpy(exception.offset, str, sizeof(str) - 1);
                exception.offset += sizeof(str) - 1;
            } else {
                memcpy(exception.offset, k, key_len);
                exception.offset += key_len;
            }

            const char str[] = ": ";
            memcpy(exception.offset, str, sizeof(str) - 1);
            exception.offset += sizeof(str) - 1;
            _exception_append_type_str(&exception, ucv_type(v));

            i++;
        }

        const char str[] = " }\n";
        memcpy(exception.offset, str, sizeof(str));

        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_CODE_INVALID_PARAMS, exception.buffer);
        orange_ucexception_free(&exception);
        return 0;
    }

    orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
    return 0;
fallback:
    orange_ucexception_free(&exception);
    orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
    return 0;
}

int orange_ucpolicy_check(const char * fname, const char * object, uc_value_t * args,
                              struct orange_blob * blob, struct orange_session * session,
                              struct orange_ucpolicy * policy, const size_t policy_size) {
    size_t policy_matches = 0;
    ucv_object_foreach(args, k, v) {
        bool found = false;

        for (size_t policy_idx = 0; policy_idx < policy_size; ++policy_idx) {
            if (strcmp(k, policy[policy_idx].name) != 0) {
                continue;
            }

            if (ucv_type(v) != policy[policy_idx].type) {
                _ucode_blob_add_invalid_args_error(fname, args, policy, policy_size, blob, session,
                    "Type of parameter '%s' to method %s from object %s does not match expected type.",
                    k, fname, object);
                return -1;
            }

            found = true;
            policy[policy_idx].value = v;
            policy[policy_idx].flags = ORANGE_UCPOLICY_FOUND;
            policy_matches++;
            break;
        }

        if (!found) {
            _ucode_blob_add_invalid_args_error(fname, args, policy, policy_size, blob, session,
                "Argument '%s' not found in policy for method %s from object %s.",
                k, fname, object);
            return -1;
        }
    }

    for (size_t policy_idx = 0; policy_idx < policy_size; ++policy_idx) {
        if (policy[policy_idx].flags & ORANGE_UCPOLICY_FOUND) {
            continue;
        }

        if (policy[policy_idx].flags & ORANGE_UCPOLICY_REQUIRED) {
            _ucode_blob_add_invalid_args_error(fname, args, policy, policy_size, blob, session,
                "Required policy argument '%s' not found in request arguments for method %s from object %s.",
                policy[policy_idx].name, fname, object);
            return -1;
        }

        if (policy[policy_idx].flags & ORANGE_UCPOLICY_OPTIONAL) {
            continue;
        }

        _ucode_blob_add_invalid_args_error(fname, args, policy, policy_size, blob, session,
                "Invalid argument flags for policy '%s' in for method %s from object %s.",
                policy[policy_idx].name, fname, object);
    }

    return 0;
}