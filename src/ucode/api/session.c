//
// Created by Riley J. Theriault (she/her) on 12/10/26.
// Email: rileyjtheriault@gmail.com
//

#include "session.h"

#include "ucode/orange_ucode.h"
#include "ucode/orange_ucpolicy.h"
#include "internal.h"

static uc_value_t * u_session_access(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "scope", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED },
        { .name = "object", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED },
        { .name = "method", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED },
        { .name = "permissions", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED }
    };

    if (orange_ucpolicy_check_args("SESSION.access", vm, nargs, policy, 4) != 0) {
        return NULL;
    }

    const char * scope = ucv_string_get(policy[0].value);
    const char * object = ucv_string_get(policy[1].value);
    const char * method = ucv_string_get(policy[2].value);
    const char * permissions = ucv_string_get(policy[3].value);

    struct orange_session * session = orange_ucode_get_session(vm);
    if (session == NULL) {
        ERROR("Failed to get session!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to get session!");
        return NULL;
    }

    bool access = false;
    if (orange_session_access(session, scope, object, method, permissions, &access) != 0) {
        ERROR("Failed to check session access for acl '%s %s %s %s'!\n", scope, object, method, permissions);
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to check session access for acl '%s %s %s %s'!", scope, object, method, permissions);
        return NULL;
    }

    return ucv_boolean_new(access);
}

static uc_value_t * u_session_get(uc_vm_t * vm, const size_t nargs) {
    if (orange_ucpolicy_check_args("SESSION.get", vm, nargs, NULL, 0) != 0) {
        return NULL;
    }

    struct orange_session * session = orange_ucode_get_session(vm);
    if (session == NULL) {
        ERROR("Failed to get session!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to get session!");
        return NULL;
    }

    struct orange_blob blob = { 0 };
    if (orange_blob_init(&blob, 0) != 0) {
        ERROR("Failed to create new blob buffer!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to create new blob buffer!");
        return NULL;
    }

    orange_session_to_blob(session, &blob);

    uc_value_t * val = NULL;
    if (orange_ucode_blob_field_to_ucv(vm, orange_blob_field_first_child(orange_blob_head(&blob)), &val) != 0) {
        orange_blob_free(&blob);
        ERROR("Failed to convert blob to ucode value!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to convert blob to ucode value!");
        return NULL;
    }
    orange_blob_free(&blob);

    return val;
}

void orange_ucode_publish_session_api(uc_vm_t * vm) {
    uc_value_t * scope = uc_vm_scope_get(vm);
    if (ucv_type(scope) != UC_OBJECT) {
        ERROR("ucode scope is not an object!\n");
        return;
    }

    uc_value_t * session_object = ucv_object_new(vm);
    if (session_object == NULL) {
        ERROR("Failed to create new ucode object!\n");
        return;
    }

    ucv_object_add(session_object, "access", ucv_cfunction_new("access", u_session_access));
    ucv_object_add(session_object, "get", ucv_cfunction_new("get", u_session_get));

    ucv_object_add(scope, "SESSION", session_object);
}