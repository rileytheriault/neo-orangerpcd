//
// Created by Riley J. Theriault (she/her) on 12/7/26.
// Email: rileyjtheriault@gmail.com
//

#include "uci.h"
#include "../../../include/shared/uci.h"

#include <ucode/lib.h>

#include "ucode/orange_ucpolicy.h"
#include "ucode/orange_ucode.h"
#include "internal.h"

static uc_value_t * u_uci_configs(uc_vm_t * vm, const size_t nargs) {
    if (orange_ucpolicy_check_args("UCI.configs", vm, nargs, NULL, 0) != 0) {
        return NULL;
    }

    struct orange_session * session = orange_ucode_get_session(vm);
    if (session == NULL) {
        ERROR("Failed to get session!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to get session!\n");
        return NULL;
    }

    struct orange_blob blob = { 0 };
    if (orange_blob_init(&blob, 0) != 0) {
        ERROR("Failed to create new blob buffer!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to create new blob buffer!");
        return NULL;
    }

    if (orange_uci_configs(&blob, session) != 0) {
        ERROR("Failed to get uci config list!\n");
        orange_blob_free(&blob);
        return NULL;
    }

    uc_value_t * res = NULL;
    if (orange_ucode_blob_field_to_ucv(vm, orange_blob_field_first_child(orange_blob_head(&blob)), &res) != 0) {
        ERROR("Failed to convert blob field to ucv!\n");
        orange_blob_free(&blob);
        return NULL;
    }

    orange_blob_free(&blob);
    return res;
}

static uc_value_t * u_uci_get(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "config", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED }
    };

    if (orange_ucpolicy_check_args("UCI.get", vm, nargs, policy, 1) != 0) {
        return NULL;
    }

    const char * config = ucv_string_get(policy[0].value);

    struct orange_session * session = orange_ucode_get_session(vm);
    if (session == NULL) {
        ERROR("Failed to get session!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to get session!\n");
        return NULL;
    }

    struct orange_blob blob = { 0 };
    if (orange_blob_init(&blob, 0) != 0) {
        ERROR("Failed to create new blob buffer!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to create new blob buffer!");
        return NULL;
    }

    if (orange_uci_load_config(config, &blob, session) != 0) {
        ERROR("Failed to get uci config for: %s!\n", config);
        orange_blob_free(&blob);
        return NULL;
    }

    uc_value_t * res = NULL;
    if (orange_ucode_blob_field_to_ucv(vm, orange_blob_field_first_child(orange_blob_head(&blob)), &res) != 0) {
        orange_blob_free(&blob);
        ERROR("Failed to convert blob field to ucv!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to convert blob field to ucv!");
        return NULL;
    }

    orange_blob_free(&blob);
    return res;
}

static uc_value_t * u_uci_set(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "config", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED },
        { .name = "values", .type = UC_OBJECT, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED }
    };

    if (orange_ucpolicy_check_args("UCI.set", vm, nargs, policy, 2) != 0) {
        return NULL;
    }

    const char * config = ucv_string_get(policy[0].value);

    struct orange_session * session = orange_ucode_get_session(vm);
    if (session == NULL) {
        ERROR("Failed to get session!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to get session!\n");
        return NULL;
    }

    struct orange_blob modified_config_blob = { 0 };
    if (orange_blob_init(&modified_config_blob, 0) != 0) {
        ERROR("Failed to init modified config blob!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to create new blob buffer!");
        return NULL;
    }

    if (orange_ucode_ucv_to_blob(policy[1].value, &modified_config_blob) != 0) {
        orange_blob_free(&modified_config_blob);
        ERROR("Failed to convert modified config to blob!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to convert modified config to blob!");
        return NULL;
    }

    const struct orange_blob_field * modified_config_table = orange_blob_field_first_child(orange_blob_head(&modified_config_blob));
    if (modified_config_table == NULL || orange_blob_field_type(modified_config_table) != ORANGE_BLOB_FIELD_TABLE) {
        orange_blob_free(&modified_config_blob);
        ERROR("Modified config must be passed as an object!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Modified config must be passed as an object!");
        return NULL;
    }

    if (orange_uci_modify_sections(config, modified_config_table, true, false, session) != 0) {
        ERROR("Failed to modify uci config!\n");
        orange_blob_free(&modified_config_blob);
        return ucv_boolean_new(false);
    }

    orange_blob_free(&modified_config_blob);
    return ucv_boolean_new(true);
}

static uc_value_t * u_uci_add(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "config", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED },
        { .name = "exist_ok", .type = UC_BOOLEAN, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED },
        { .name = "values", .type = UC_OBJECT, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED }
    };

    if (orange_ucpolicy_check_args("UCI.add", vm, nargs, policy, 3) != 0) {
        return NULL;
    }

    const char * config = ucv_string_get(policy[0].value);
    const bool exist_ok = ucv_boolean_get(policy[1].value);

    struct orange_session * session = orange_ucode_get_session(vm);
    if (session == NULL) {
        ERROR("Failed to get session!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to get session!\n");
        return NULL;
    }

    struct orange_blob modified_config_blob = { 0 };
    if (orange_blob_init(&modified_config_blob, 0) != 0) {
        ERROR("Failed to init modified config blob!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to create new blob buffer!");
        return NULL;
    }

    if (orange_ucode_ucv_to_blob(policy[2].value, &modified_config_blob) != 0) {
        orange_blob_free(&modified_config_blob);
        ERROR("Failed to convert modified config to blob!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to convert modified config to blob!");
        return NULL;
    }

    const struct orange_blob_field *modified_config_table =
        orange_blob_field_first_child(orange_blob_head(&modified_config_blob));
    if (modified_config_table == NULL || orange_blob_field_type(modified_config_table) != ORANGE_BLOB_FIELD_TABLE) {
        orange_blob_free(&modified_config_blob);
        ERROR("Modified config must be passed as an object!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Modified config must be passed as an object!");
        return NULL;
    }

    if (orange_uci_modify_sections(config, modified_config_table, exist_ok, true, session) != 0) {
        ERROR("Failed to modify uci config!\n");
        orange_blob_free(&modified_config_blob);
        return ucv_boolean_new(false);
    }

    orange_blob_free(&modified_config_blob);
    return ucv_boolean_new(true);
}

static uc_value_t * u_uci_delete(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "config", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED },
        { .name = "values", .type = UC_OBJECT, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED }
    };

    if (orange_ucpolicy_check_args("UCI.delete", vm, nargs, policy, 2) != 0) {
        return NULL;
    }

    const char * config = ucv_string_get(policy[0].value);

    struct orange_session * session = orange_ucode_get_session(vm);
    if (session == NULL) {
        ERROR("Failed to get session!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to get session!\n");
        return NULL;
    }

    struct orange_blob modified_config_blob = { 0 };
    if (orange_blob_init(&modified_config_blob, 0) != 0) {
        ERROR("Failed to init modified config blob!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to create new blob buffer!");
        return NULL;
    }

    if (orange_ucode_ucv_to_blob(policy[1].value, &modified_config_blob) != 0) {
        orange_blob_free(&modified_config_blob);
        ERROR("Failed to convert modified config to blob!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to convert modified config to blob!");
        return NULL;
    }

    const struct orange_blob_field * deleted_config = orange_blob_field_first_child(orange_blob_head(&modified_config_blob));
    if (deleted_config == NULL || orange_blob_field_type(deleted_config) != ORANGE_BLOB_FIELD_TABLE) {
        orange_blob_free(&modified_config_blob);
        ERROR("Deletions must be passed as an object!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Deletions must be passed as an object!");
        return NULL;
    }

    if (orange_uci_modify_sections(config, deleted_config, true, false, session) != 0) {
        ERROR("Failed to modify uci config!\n");
        orange_blob_free(&modified_config_blob);
        return ucv_boolean_new(false);
    }

    orange_blob_free(&modified_config_blob);
    return ucv_boolean_new(true);
}

static uc_value_t * u_uci_commit(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "config", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED },
        { .name = "overwrite", .type = UC_BOOLEAN, .value = NULL, .flags = ORANGE_UCPOLICY_OPTIONAL }
    };

    if (orange_ucpolicy_check_args("UCI.commit", vm, nargs, policy, 2) != 0) {
        return NULL;
    }

    const char * config = ucv_string_get(policy[0].value);
    const bool overwrite = policy[1].value != NULL ? ucv_boolean_get(policy[1].value) : false;

    struct orange_session * session = orange_ucode_get_session(vm);
    if (session == NULL) {
        ERROR("Failed to get session!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to get session!\n");
        return NULL;
    }

    if (orange_uci_commit(config, overwrite, session) != 0) {
        ERROR("Failed to commit uci config!\n");
        return ucv_boolean_new(false);
    }

    return ucv_boolean_new(true);
}

void orange_ucode_publish_uci_api(uc_vm_t * vm) {
    uc_value_t * scope = uc_vm_scope_get(vm);
    if (ucv_type(scope) != UC_OBJECT) {
        ERROR("ucode scope is not an object!\n");
        return;
    }

    uc_value_t * uci_object = ucv_object_new(vm);
    if (uci_object == NULL) {
        ERROR("Failed to create new ucode object!\n");
        return;
    }

    ucv_object_add(uci_object, "configs", ucv_cfunction_new("configs", u_uci_configs));
    ucv_object_add(uci_object, "get", ucv_cfunction_new("get", u_uci_get));
    ucv_object_add(uci_object, "set", ucv_cfunction_new("set", u_uci_set));
    ucv_object_add(uci_object, "add", ucv_cfunction_new("add", u_uci_add));
    ucv_object_add(uci_object, "delete", ucv_cfunction_new("delete", u_uci_delete));
    ucv_object_add(uci_object, "commit", ucv_cfunction_new("commit", u_uci_commit));

    ucv_object_add(scope, "UCI", uci_object);
}
