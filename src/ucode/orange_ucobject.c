//
// Created by Riley J. Theriault (she/her) on 12/7/26.
// Email: rileyjtheriault@gmail.com
//

#include "orange_ucobject.h"

#include <ucode/lib.h>
#include <ucode/compiler.h>

#include "orange_ucode.h"
#include "api/uci.h"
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
}

static void _set_session_ptr(uc_vm_t * vm, struct orange_session * session) {
    uc_value_t * scope = uc_vm_scope_get(vm);
    if (ucv_type(scope) != UC_OBJECT) {
        ERROR("ucode scope is not an object!\n");
        return;
    }

    ucv_object_add(scope, "_orangerpcd_session_ptr", ucv_int64_new((int64_t)(uintptr_t)(session)));
}

int orange_ucobject_init(struct orange_ucobject * self, char * name) {
    uc_vm_init(&self->vm, &uc_config);
    uc_stdlib_load(uc_vm_scope_get(&self->vm));

    _publish_apis(&self->vm);

    if (pthread_mutex_init(&self->lock, NULL) != 0) {
        return -1;
    }

    if (orange_blob_init(&self->signature, 0) != 0) {
        return -1;
    }

    self->name = name;

    return 0;
}

int orange_ucobject_load(struct orange_ucobject * self, const char * file, struct orange_blob * signatures) {
    pthread_mutex_lock(&self->lock);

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
        ERROR("Plugin %s did not return an object! (rc=%i)\n", rc);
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

    const orange_blob_offset_t root = orange_blob_open_table(&self->signature);
    ucv_object_foreach(self->exports, k, v) {
        {
            orange_blob_put_string(&self->signature, k);
            const orange_blob_offset_t m = orange_blob_open_array(&self->signature);
            orange_blob_close_array(&self->signature, m);
        }

        if (signatures != NULL) {
            orange_blob_put_string(signatures, k);
            const orange_blob_offset_t m = orange_blob_open_array(signatures);
            orange_blob_close_array(signatures, m);
        }
    }
    orange_blob_close_table(&self->signature, root);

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

    uc_value_t * function = ucv_object_get(self->exports, method, NULL);
    if (!ucv_is_callable(function)) {
        ERROR("Cannot call %s on %s: not callable!\n", method, self->name);
        orange_blob_add_jsonrpc_error(blob, -1, "Cannot call %s on %s: not callable!", method, self->name);
        goto fail;
    }

    uc_value_t * args = NULL;
    if (orange_ucode_blob_field_to_ucv(vm, arg_table, &args) != 0) {
        ERROR("Failed to convert blob arguments to ucode arguments!\n");
        orange_blob_add_jsonrpc_error(blob, -1, "Failed to convert blob arguments to ucode arguments!");
        goto fail;
    }

    uc_vm_stack_push(vm, ucv_get(function));
    uc_vm_stack_push(vm, args);

    if (uc_vm_call(vm, false, 1) != 0) {
        ERROR("Error calling %s on %s!\n", method, self->name);
        orange_blob_add_jsonrpc_error(blob, -1, "Error calling %s on %s!", method, self->name);
        goto fail;
    }

    uc_value_t * res = uc_vm_stack_pop(vm);

    if (ucv_type(res) == UC_OBJECT) {
        if (orange_blob_put_string(blob, "result") == NULL) {
            ucv_put(res);
            goto error;
        }
        if (orange_ucode_ucv_to_blob(res, blob) != 0) {
            ucv_put(res);
            ERROR("Failed to convert ucode result object to blob table after calling %s on %s!\n", method, self->name);
            orange_blob_add_jsonrpc_error(blob, -1, "Failed to convert ucode result object to blob table after calling %s on %s!", method, self->name);
            goto fail;
        }
    } else if (ucv_type(res) == UC_STRING) {
        orange_blob_add_jsonrpc_error(blob, -1, "Call to %s on %s returned error! Error: %s", method, self->name, ucv_string_get(res));
        ucv_put(res);
        goto fail;
    } else if (ucv_type(res) == UC_INTEGER) {
        const int64_t code = ucv_int64_get(res);
        ucv_put(res);
        if (code >= 0) {
            if (orange_blob_put_string(blob, "result") == NULL) {
                goto error;
            }
            const orange_blob_offset_t t = orange_blob_open_table(blob);
            if (t == ORANGE_BLOB_INVALID_OFFSET) {
                ucv_put(res);
                goto error;
            }
            if (orange_blob_put_string(blob, "status") == NULL) {
                goto error;
            }
            if (orange_blob_put_int(blob, code) == NULL) {
                goto error;
            }
            orange_blob_close_table(blob, t);

            pthread_mutex_unlock(&self->lock);
            return 0;
        }

        orange_blob_add_jsonrpc_error(blob, code, "Error while calling %s on %s!", method, self->name);
        ucv_put(res);
        goto fail;
    } else {
        if (orange_blob_put_string(blob, "result") == NULL) {
            ucv_put(res);
            goto error;
        }
        const orange_blob_offset_t t = orange_blob_open_table(blob);
        if (t == ORANGE_BLOB_INVALID_OFFSET) {
            ucv_put(res);
            goto error;
        }
        orange_blob_close_table(blob, t);
    }

    ucv_put(res);
    pthread_mutex_unlock(&self->lock);
    return 0;

fail:
    pthread_mutex_unlock(&self->lock);
    return 1;
error:
    pthread_mutex_unlock(&self->lock);
    return -1;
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

    uc_vm_free(&self->vm);

    if (self->signature.buffer != NULL) {
        orange_blob_free(&self->signature);
    }

    free(self->name);
    self->name = NULL;
    
    pthread_mutex_unlock(&self->lock);
    pthread_mutex_destroy(&self->lock);
}