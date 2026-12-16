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
#include "orange_ucexception.h"
#ifdef ORANGE_WITH_IWINFO
#include "api/iwinfo.h"
#endif
#include "api/json.h"
#include "api/session.h"
#ifdef ORANGE_WITH_UBUS
#include "api/ubus.h"
#endif
#include "api/encoding.h"
#include "api/crng.h"
#include "api/hash.h"
#include "api/system.h"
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
    orange_ucode_publish_json_api(vm);
    orange_ucode_publish_session_api(vm);
#ifdef ORANGE_WITH_UBUS
    orange_ucode_publish_ubus_api(vm);
#endif
    orange_ucode_publish_system_api(vm);
    orange_ucode_publish_hash_api(vm);
    orange_ucode_publish_crng_api(vm);
    orange_ucode_publish_encoding_api(vm);
}

static void _set_session_ptr(uc_vm_t * vm, struct orange_session * session) {
    uc_value_t * scope = uc_vm_scope_get(vm);
    if (ucv_type(scope) != UC_OBJECT) {
        ERROR("ucode scope is not an object!\n");
        return;
    }

    ucv_object_add(scope, "__orangerpcd_session_ptr", ucv_int64_new((int64_t)(uintptr_t)(session)));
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

    orange_blob_put_string(signatures, self->name);
    const orange_blob_offset_t method_table = orange_blob_open_table(signatures);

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

        uc_value_t * policy_object = ucv_object_get(v, "policy", NULL);
        if (ucv_type(policy_object) != UC_OBJECT) {
            ERROR("Method %s loaded from plugin %s does not have an object with a 'policy' object member.\n", k, file);
            goto error;
        }

        function->policy_size = 0;
        ucv_object_foreach(policy_object, t_arg_name, t_arg_type) {
            function->policy_size++;
        }

        function->policy = calloc(function->policy_size, sizeof(struct orange_ucpolicy));
        if (function->policy == NULL) {
            ERROR("Failed to allocate policy for method %s loaded from plugin %s!\n", k, file);
            goto error;
        }

        orange_blob_put_string(signatures, k);
        const orange_blob_offset_t sig_table = orange_blob_open_table(signatures);

        size_t i = 0;
        ucv_object_foreach(policy_object, arg_name, arg_type) {
            if (ucv_type(arg_type) != UC_STRING) {
                ERROR("Failed to load signature for method %s loaded from plugin %s:\n    Type of signature for agument '%s' is %s, expected string.\n", k, file, arg_name, ucv_typename(arg_type));
                goto error;
            }

            struct orange_ucpolicy * policy = &function->policy[i];

            policy->name = strdup(arg_name);
            if (policy->name == NULL) {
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
                ERROR("Failed to load signature for method %s loaded from plugin %s:\n    No typename for argument '%s'.\n    Accepted types: s, i, d, b, a, o.\n    Accepted modifiers: appending ? makes the argument optional.\n", k, file, arg_name);
                goto error;
            }

            switch (*type_str) {
                case 'S':
                case 's': {
                    policy->type = UC_STRING;
                    break;
                }
                case 'I':
                case 'i': {
                    policy->type = UC_INTEGER;
                    break;
                }
                case 'D':
                case 'd': {
                    policy->type = UC_DOUBLE;
                    break;
                }
                case 'B':
                case 'b': {
                    policy->type = UC_BOOLEAN;
                    break;
                }
                case 'A':
                case 'a': {
                    policy->type = UC_ARRAY;
                    break;
                }
                case 'O':
                case 'o': {
                    policy->type = UC_OBJECT;
                    break;
                }
                default: {
                    ERROR("Failed to load signature for method %s loaded from plugin %s:\n    Unknown type '%s' for argument '%s'.\n    Accepted types: s, i, d, b, a, o.\n    Accepted modifiers: appending ? makes the argument optional.\n", k, file, type_str, arg_name);
                    goto error;
                }
            }

            orange_blob_put_string(signatures, arg_name);
            orange_blob_put_string(signatures, orange_uctype_to_str(policy->type));

            if (type_str_len == 1) {
                policy->flags = ORANGE_UCPOLICY_REQUIRED;
                i++;
                continue;
            }

            if (type_str_len == 2 && type_str[1] == '?') {
                policy->flags = ORANGE_UCPOLICY_OPTIONAL;
                i++;
                continue;
            }

            ERROR("Failed to load signature for method %s loaded from plugin %s:\n    Unknown type '%s' for argument '%s'.\n    Accepted types: s, i, d, b, a, o.\n    Accepted modifiers: appending ? makes the argument optional.\n", k, file, type_str, arg_name);
            goto error;
        }

        orange_blob_close_table(signatures, sig_table);
    }

    orange_blob_close_table(signatures, method_table);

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
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_CODE_METHOD_NOT_FOUND, "Cannot call %s on %s: method not found!", method, self->name);
        goto fail;
    }

    const struct orange_ucfunction * function = orange_hashmap_get_index_value(&self->functions, function_idx, struct orange_ucfunction);

    uc_value_t * args = NULL;
    if (orange_ucode_blob_field_to_ucv(vm, arg_table, &args) != 0) {
        ERROR("Failed to convert blob arguments to ucode arguments!\n");
        orange_blob_add_jsonrpc_error(blob, -1, "Failed to convert blob arguments to ucode arguments!");
        goto fail;
    }

    if (orange_ucpolicy_check(method, self->name, args, blob, session, function->policy, function->policy_size) != 0) {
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
            if (orange_ucexception_get_stacktrace(vm, session, blob, self, "Syntax", method) != 0) {
                goto fail;
            }
            break;
        }
        case EXCEPTION_RUNTIME: {
            if (orange_ucexception_get_stacktrace(vm, session, blob, self, "Runtime", method) != 0) {
                goto fail;
            }
            break;
        }
        case EXCEPTION_TYPE: {
            if (orange_ucexception_get_stacktrace(vm, session, blob, self, "Type", method) != 0) {
                goto fail;
            }
            break;
        }
        case EXCEPTION_REFERENCE: {
            if (orange_ucexception_get_stacktrace(vm, session, blob, self, "Reference", method) != 0) {
                goto fail;
            }
            break;
        }
        case EXCEPTION_USER: {
            if (orange_ucexception_get_stacktrace(vm, session, blob, self, "Implementation", method) != 0) {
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
        default: {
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
                function->policy[p].name = NULL;
            }
        }
        free(function->policy);
        function->policy = NULL;
    }
    orange_hashmap_free(&self->functions);

    uc_vm_free(&self->vm);

    free(self->name);
    self->name = NULL;

    free(self->path);
    self->path = NULL;
    
    pthread_mutex_unlock(&self->lock);
    pthread_mutex_destroy(&self->lock);
}