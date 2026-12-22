//
// Created by Riley J. Theriault (she/her) on 12/15/26.
// Email: rileyjtheriault@gmail.com
//

#include "encoding.h"
#include "utils/encoding/base64.h"
#include "ucode/orange_ucpolicy.h"
#include "utils/encoding/base32.h"
#include "internal.h"

static uc_value_t * u_base32_encode(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "input", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED }
    };

    if (orange_ucpolicy_check_args("BASE32.encode", vm, nargs, policy, 1) != 0) {
        return NULL;
    }

    char * encoded = NULL;
    size_t len = 0;
    if (base32_encode((const uint8_t *)(ucv_string_get(policy[0].value)),
        ucv_string_length(policy[0].value), &encoded, &len) != 0) {
        ERROR("Failed to decode base64!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to decode base32!");
        return NULL;
    }

    uc_value_t * str = ucv_string_new(encoded);
    free(encoded);
    if (str == NULL) {
        ERROR("Failed to create new ucode string!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to create new ucode string!");
        return NULL;
    }

    return str;
}

static uc_value_t * u_base32_decode(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "base32", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED }
    };

    if (orange_ucpolicy_check_args("BASE32.decode", vm, nargs, policy, 1) != 0) {
        return NULL;
    }

    uint8_t * decoded = NULL;
    size_t len = 0;
    if (base32_decode(ucv_string_get(policy[0].value),
        ucv_string_length(policy[0].value), &decoded, &len) != 0) {
        ERROR("Failed to decode base64!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to decode base32!");
        return NULL;
    }

    uc_value_t * str = ucv_string_new((const char *)(decoded));
    free(decoded);
    if (str == NULL) {
        ERROR("Failed to create new ucode string!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to create new ucode string!");
        return NULL;
    }

    return str;
}

static uc_value_t * u_base64_encode(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "input", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED }
    };

    if (orange_ucpolicy_check_args("BASE64.encode", vm, nargs, policy, 1) != 0) {
        return NULL;
    }

    char * encoded = NULL;
    size_t len = 0;
    if (base64_encode((const uint8_t *)(ucv_string_get(policy[0].value)),
        ucv_string_length(policy[0].value), &encoded, &len) != 0) {
        ERROR("Failed to decode base64!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to decode base64!");
        return NULL;
    }

    uc_value_t * str = ucv_string_new(encoded);
    free(encoded);
    if (str == NULL) {
        ERROR("Failed to create new ucode string!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to create new ucode string!");
        return NULL;
    }

    return str;
}

static uc_value_t * u_base64_decode(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "base64", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED }
    };

    if (orange_ucpolicy_check_args("BASE64.decode", vm, nargs, policy, 1) != 0) {
        return NULL;
    }

    uint8_t * decoded = NULL;
    size_t len = 0;
    if (base64_decode(ucv_string_get(policy[0].value),
        ucv_string_length(policy[0].value), &decoded, &len) != 0) {
        ERROR("Failed to decode base64!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to decode base64!");
        return NULL;
    }

    uc_value_t * str = ucv_string_new((const char *)(decoded));
    free(decoded);
    if (str == NULL) {
        ERROR("Failed to create new ucode string!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to create new ucode string!");
        return NULL;
    }

    return str;
}

void orange_ucode_publish_encoding_api(uc_vm_t * vm) {
    uc_value_t * scope = uc_vm_scope_get(vm);
    if (ucv_type(scope) != UC_OBJECT) {
        ERROR("ucode scope is not an object!\n");
        return;
    }

    uc_value_t * base32_object = ucv_object_new(vm);
    if (base32_object == NULL) {
        ERROR("Failed to create new ucode object!\n");
        return;
    }

    ucv_object_add(base32_object, "encode", ucv_cfunction_new("encode", u_base32_encode));
    ucv_object_add(base32_object, "decode", ucv_cfunction_new("decode", u_base32_decode));

    ucv_object_add(scope, "BASE32", base32_object);

    uc_value_t * base64_object = ucv_object_new(vm);
    if (base64_object == NULL) {
        ERROR("Failed to create new ucode object!\n");
        return;
    }

    ucv_object_add(base64_object, "encode", ucv_cfunction_new("encode", u_base64_encode));
    ucv_object_add(base64_object, "decode", ucv_cfunction_new("decode", u_base64_decode));

    ucv_object_add(scope, "BASE64", base64_object);
}