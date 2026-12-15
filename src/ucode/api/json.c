//
// Created by Riley J. Theriault (she/her) on 12/10/26.
// Email: rileyjtheriault@gmail.com
//

#include "json.h"

#include "blobpack/orange_blob_json.h"
#include "ucode/orange_ucode.h"
#include "ucode/orange_ucpolicy.h"
#include "utils/internal.h"

static uc_value_t * u_json_encode(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "object", .type = UC_OBJECT, .value = NULL, .flags = ORANGE_UCPOLICY_OPTIONAL },
        { .name = "array", .type = UC_ARRAY, .value = NULL, .flags = ORANGE_UCPOLICY_OPTIONAL }
    };

    if (orange_ucpolicy_check_args("JSON.encode", vm, nargs, policy, 2) != 0) {
        return NULL;
    }

    if (policy[0].value == NULL && policy[1].value == NULL) {
        orange_ucpolicy_check_args("JSON.encode", vm, 0, policy, 2);
        return NULL;
    }

    struct orange_blob blob = { 0 };
    if (orange_blob_init(&blob, 0) != 0) {
        ERROR("Failed to initialize binary blob!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to initialize binary blob!");
        return NULL;
    }

    uc_value_t * val = policy[0].value != NULL ? policy[0].value : policy[1].value;

    if (orange_ucode_ucv_to_blob(val, &blob) != 0) {
        orange_blob_free(&blob);
        ERROR("Failed to convert ucode %s to binary blob!\n", ucv_typename(val));
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to convert ucode %s to binary blob!", ucv_typename(val));
        return NULL;
    }

    char * json = NULL;
    size_t json_len = 0;
    if (orange_blob_field_to_json(orange_blob_field_first_child(orange_blob_head(&blob)), &json, &json_len) != 0) {
        orange_blob_free(&blob);
        ERROR("Failed to convert ucode %s to JSON!\n", ucv_typename(val));
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to convert ucode %s to JSON!", ucv_typename(val));
        return NULL;
    }
    orange_blob_free(&blob);

    uc_value_t * str = ucv_string_new(json);
    free(json);

    if (str == NULL) {
        ERROR("Failed to create new ucode string!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to create new ucode string!");
        return NULL;
    }

    return str;
}

static uc_value_t * u_json_decode(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "json", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED }
    };

    if (orange_ucpolicy_check_args("JSON.decode", vm, nargs, policy, 1) != 0) {
        return NULL;
    }

    const char * json = ucv_string_get(policy[0].value);

    struct orange_blob blob = { 0 };
    if (orange_blob_init(&blob, 0) != 0) {
        ERROR("Failed to initialize binary blob!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to initialize binary blob!");
        return NULL;
    }

    const int json_ret = orange_blob_put_json(&blob, json, ucv_string_length(policy[0].value));
    if (json_ret < 0) {
        orange_blob_free(&blob);
        ERROR("Failed to parse JSON!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to parse JSON!");
        return NULL;
    }

    if (json_ret > 0) {
        const char * parse_error = orange_blob_field_get_string(
            orange_blob_field_first_child(orange_blob_head(&blob)));
        ERROR("JSON parse error: %s", parse_error);
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "JSON parse error: %s", parse_error);
        orange_blob_free(&blob);
        return NULL;
    }

    uc_value_t * val = NULL;
    if (orange_ucode_blob_field_to_ucv(vm, orange_blob_field_first_child(orange_blob_head(&blob)), &val) != 0) {
        orange_blob_free(&blob);
        ERROR("Failed to convert JSON blob to ucode value!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to convert JSON blob to ucode value!");
        return NULL;
    }
    orange_blob_free(&blob);

    return val;
}

void orange_ucode_publish_json_api(uc_vm_t * vm) {
    uc_value_t * scope = uc_vm_scope_get(vm);
    if (ucv_type(scope) != UC_OBJECT) {
        ERROR("ucode scope is not an object!\n");
        return;
    }

    uc_value_t * json_object = ucv_object_new(vm);
    if (json_object == NULL) {
        ERROR("Failed to create new ucode object!\n");
        return;
    }

    ucv_object_add(json_object, "encode", ucv_cfunction_new("encode", u_json_encode));
    ucv_object_add(json_object, "decode", ucv_cfunction_new("decode", u_json_decode));

    ucv_object_add(scope, "JSON", json_object);
}