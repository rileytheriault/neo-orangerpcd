//
// Created by Riley J. Theriault (she/her) on 12/9/26.
// Email: rileyjtheriault@gmail.com
//

#include "orange_uchelpers.h"

#include <ucode/lib.h>

#include "utils/internal.h"
#include "blobpack/orange_blob.h"
#include "rpc/json_rpc.h"
#include "rpc/orange_session.h"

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

static int _get_signature(const char * fname, const struct orange_ucpolicy * policy, const size_t policy_size, char ** buf, size_t * buf_size) {
    int snprintf_ret = policy != NULL ? snprintf(*buf, *buf_size, "%s(", fname) : snprintf(*buf, *buf_size, "%s()", fname);
    if (snprintf_ret < 0 || snprintf_ret >= *buf_size) {
        return -1;
    }
    if (policy == NULL) {
        return 0;
    }
    *buf_size -= snprintf_ret;
    *buf += snprintf_ret;
    for (size_t i = 0; i < policy_size; ++i) {
        if (policy[i].name != NULL) {
            snprintf_ret = snprintf(*buf, *buf_size, i == policy_size - 1 ? "%s %s)" : "%s %s, ", _type_to_str(policy[i].type), policy[i].name);
            if (snprintf_ret < 0 || snprintf_ret >= *buf_size) {
                return -1;
            }
            *buf_size -= snprintf_ret;
            *buf += snprintf_ret;
        } else {
            snprintf_ret = snprintf(*buf, *buf_size, i == policy_size - 1 ? "%s)" : "%s, ", _type_to_str(policy[i].type));
            if (snprintf_ret < 0 || snprintf_ret >= *buf_size) {
                return -1;
            }
            *buf_size -= snprintf_ret;
            *buf += snprintf_ret;
        }
    }
    return 0;
}

static int _get_given_args(const char * fname, uc_vm_t * vm, const size_t nargs, char ** buf, size_t * buf_size) {
    int snprintf_ret = nargs != 0 ? snprintf(*buf, *buf_size, "%s(", fname) : snprintf(*buf, *buf_size, "%s()", fname);
    if (snprintf_ret < 0 || snprintf_ret >= *buf_size) {
        return -1;
    }
    *buf_size -= snprintf_ret;
    *buf += snprintf_ret;
    for (size_t i = 0; i < nargs; ++i) {
        uc_value_t * arg = uc_fn_arg(i);
        snprintf_ret = snprintf(*buf, *buf_size, i == nargs - 1 ? "%s)" : "%s, ", ucv_typename(arg));
        if (snprintf_ret < 0 || snprintf_ret >= *buf_size) {
            return -1;
        }
        *buf_size -= snprintf_ret;
        *buf += snprintf_ret;
    }
    return 0;
}

static int _ucode_api_error(const char * fname, uc_vm_t * vm, const size_t nargs, const struct orange_ucpolicy * policy,
    const size_t policy_size, const uc_exception_type_t type, const char * error, ...) {
    char error_buffer[2048];
    char * buf_pos = error_buffer;
    size_t buf_size = sizeof(error_buffer);
    int snprintf_ret = snprintf(buf_pos, buf_size, "ucode C API Error:\n    ");
    if (snprintf_ret < 0 || snprintf_ret >= buf_size) {
        return -1;
    }
    buf_size -= snprintf_ret;
    buf_pos += snprintf_ret;
    va_list va_args;
    va_start(va_args, error);
    snprintf_ret = vsnprintf(buf_pos, buf_size, error, va_args);
    va_end(va_args);
    if (snprintf_ret < 0 || snprintf_ret >= buf_size) {
        return -1;
    }
    buf_size -= snprintf_ret;
    buf_pos += snprintf_ret;
    snprintf_ret = snprintf(buf_pos, buf_size, "\n        Expected: ");
    if (snprintf_ret < 0 || snprintf_ret >= buf_size) {
        return -1;
    }
    buf_size -= snprintf_ret;
    buf_pos += snprintf_ret;
    if (_get_signature(fname, policy, policy_size, &buf_pos, &buf_size) != 0) {
        return -1;
    }
    snprintf_ret = snprintf(buf_pos, buf_size, "\n        Got: ");
    if (snprintf_ret < 0 || snprintf_ret >= buf_size) {
        return -1;
    }
    buf_size -= snprintf_ret;
    buf_pos += snprintf_ret;
    if (_get_given_args(fname, vm, nargs, &buf_pos, &buf_size) != 0) {
        return -1;
    }
    snprintf_ret = snprintf(buf_pos, buf_size, "\n");
    if (snprintf_ret < 0 || snprintf_ret >= buf_size) {
        return -1;
    }
    ERROR(error_buffer);
    uc_vm_raise_exception(vm, type, error_buffer);
    return 0;
}

int orange_ucode_check_args(const char * fname, uc_vm_t * vm, const size_t nargs,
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

        policy[policy_idx].value = NULL;
        policy_idx++;
    }

    return 0;
}

static int _ucode_blob_add_invalid_args_error(const char * fname, uc_value_t * args,
                                              const struct orange_ucpolicy * policy, const size_t policy_size,
                                              struct orange_blob * blob, struct orange_session * session,
                                              const char * error, ...) {
    bool debug_access = false;
    if (orange_session_access(session, "orange", "debug", "*", "r", &debug_access) == 0 && debug_access) {
        char error_buffer[4096];
        char * buf_pos = error_buffer;
        size_t buf_size = sizeof(error_buffer);
        int snprintf_ret = snprintf(buf_pos, buf_size, "ucode RPC Error:\n    ");
        if (snprintf_ret < 0 || snprintf_ret >= buf_size) {
            goto fallback;
        }
        buf_size -= snprintf_ret;
        buf_pos += snprintf_ret;
        va_list va_args;
        va_start(va_args, error);
        snprintf_ret = vsnprintf(buf_pos, buf_size, error, va_args);
        va_end(va_args);
        if (snprintf_ret < 0 || snprintf_ret >= buf_size) {
            goto fallback;
        }
        buf_size -= snprintf_ret;
        buf_pos += snprintf_ret;
        snprintf_ret = snprintf(buf_pos, buf_size, "\n        Expected: ");
        if (snprintf_ret < 0 || snprintf_ret >= buf_size) {
            goto fallback;
        }
        buf_size -= snprintf_ret;
        buf_pos += snprintf_ret;
        if (_get_signature(fname, policy, policy_size, &buf_pos, &buf_size) != 0) {
            goto fallback;
        }
        snprintf_ret = snprintf(buf_pos, buf_size, "\n        Got: %s(", fname);
        if (snprintf_ret < 0 || snprintf_ret >= buf_size) {
            goto fallback;
        }
        buf_size -= snprintf_ret;
        buf_pos += snprintf_ret;
        size_t i = 0;
        ucv_object_foreach(args, k, v) {
            if (i >= 20) {
                break;
            }
            snprintf_ret = i != 0 ? snprintf(buf_pos, buf_size, ", %s %s", k, ucv_typename(v)) :
                                    snprintf(buf_pos, buf_size, "%s %s", k, ucv_typename(v));
            if (snprintf_ret < 0 || snprintf_ret >= buf_size) {
                goto fallback;
            }
            buf_size -= snprintf_ret;
            buf_pos += snprintf_ret;
        }
        snprintf_ret = snprintf(buf_pos, buf_size, ")\n");
        if (snprintf_ret < 0 || snprintf_ret >= buf_size) {
            goto fallback;
        }
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_CODE_INVALID_PARAMS, error_buffer);
        return 0;
    }
fallback:
    orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
    return 0;
}

int orange_ucode_check_policy(const char * fname, const char * object, uc_value_t * args,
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
                _ucode_blob_add_invalid_args_error(fname, args, policy, policy_size, blob, session, "Type of parameter '%s' to method %s from object %s does not match expected type.", k, fname, object);
                return -1;
            }

            found = true;
            policy[policy_idx].value = v;
            policy[policy_idx].flags = ORANGE_UCPOLICY_FOUND;
            policy_matches++;
            break;
        }

        if (!found) {
            _ucode_blob_add_invalid_args_error(fname, args, policy, policy_size, blob, session, "Argument '%s' not found in policy for method %s from object %s.", k, fname, object);
            return -1;
        }
    }

    for (size_t policy_idx = 0; policy_idx < policy_size; ++policy_idx) {
        if (policy[policy_idx].flags & ORANGE_UCPOLICY_FOUND) {
            continue;
        }

        if (policy[policy_idx].flags & ORANGE_UCPOLICY_REQUIRED) {
            _ucode_blob_add_invalid_args_error(fname, args, policy, policy_size, blob, session, "Policy argument '%s' not found in request arguments for method %s from object %s.", policy[policy_idx].name, fname, object);
            return -1;
        }
    }

    return 0;
}