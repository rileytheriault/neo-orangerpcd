//
// Created by Riley J. Theriault (she/her) on 12/10/26.
// Email: rileyjtheriault@gmail.com
//

#include "ubus.h"

#ifdef ORANGE_WITH_UBUS


#include <libubus.h>
#include <libubox/blobmsg_json.h>

#include "blobpack/orange_blob.h"
#include "blobpack/orange_blob_json.h"
#include "ucode/orange_ucode.h"

#include "utils/internal.h"
#include "ucode/orange_ucpolicy.h"

struct ubus_result_data {
    char * json_str;
};

// ReSharper disable once CppParameterMayBeConstPtrOrRef
static void _ubus_cb(struct ubus_request * request, int type, struct blob_attr * message) {
    struct ubus_result_data * res = (struct ubus_result_data *)(request->priv);

    char * json = blobmsg_format_json(message, true);
    if (json != NULL) {
        res->json_str = json;
    }
}

static uc_value_t * u_ubus_call(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "object", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED },
        { .name = "method", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED },
        { .name = "params", .type = UC_OBJECT, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED }
    };

    if (orange_ucpolicy_check_args("UBUS.call", vm, nargs, policy, 3) != 0) {
        return NULL;
    }

    const char * object = ucv_string_get(policy[0].value);
    const char * method = ucv_string_get(policy[1].value);

    struct orange_blob blob = { 0 };
    if (orange_blob_init(&blob, 0) != 0) {
        ERROR("Failed to init blob buffer!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to init blob buffer!");
        return NULL;
    }

    if (orange_ucode_ucv_to_blob(policy[2].value, &blob)) {
        orange_blob_free(&blob);
        ERROR("Failed to parse arguments!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to parse arguments!");
        return NULL;
    }

    char * json_args = NULL;
    size_t json_length = 0;
    if (orange_blob_field_to_json(orange_blob_field_first_child(orange_blob_head(&blob)), &json_args, &json_length) != 0) {
        orange_blob_free(&blob);
        ERROR("Failed to parse arguments to JSON string!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to parse arguments to JSON string!");
        return NULL;
    }

    orange_blob_free(&blob);

    struct ubus_context * context = ubus_connect(NULL);
    if (context == NULL) {
        free(json_args);
        ERROR("Failed to connect to ubus!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to connect to ubus!");
        return NULL;
    }

    uint32_t id = 0;
    int ret = ubus_lookup_id(context, object, &id);

    if (ret != 0) {
        ubus_free(context);
        free(json_args);
        ERROR("Failed to lookup '%s': %s\n", object, ubus_strerror(ret));
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to lookup '%s': %s\n", object, ubus_strerror(ret));
        return NULL;
    }

    struct blob_buf b = { 0 };
    struct blob_attr * msg_data = NULL;

    blob_buf_init(&b, 0);

    if (!blobmsg_add_json_from_string(&b, json_args)) {
        blob_buf_free(&b);
        ubus_free(context);
        free(json_args);
        ERROR("Failed to parse JSON arguments to libubox blob!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to parse JSON arguments to libubox blob!");
        return NULL;
    }

    msg_data = b.head;

    struct ubus_result_data result = { .json_str = NULL };

    ret = ubus_invoke(context, id, method, msg_data, _ubus_cb, &result, UBUS_TIMEOUT);

    blob_buf_free(&b);

    ubus_free(context);
    free(json_args);

    if (ret != 0) {
        if (result.json_str != NULL) {
            free(result.json_str);
        }
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "%s", ubus_strerror(ret));
        return NULL;
    }

    if (result.json_str != NULL) {
        if (orange_blob_init(&blob, 0) != 0) {
            ERROR("Failed to init blob buffer!\n");
            uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to init blob buffer!");
            return NULL;
        }

        if (orange_blob_put_json(&blob, result.json_str, strlen(result.json_str)) != 0) {
            orange_blob_free(&blob);
            free(result.json_str);
            ERROR("Failed to parse ubus JSON response!\n");
            uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to parse ubus JSON response!");
            return NULL;
        }
        free(result.json_str);

        uc_value_t * res = NULL;
        if (orange_ucode_blob_field_to_ucv(vm, orange_blob_field_first_child(orange_blob_head(&blob)), &res) != 0) {
            orange_blob_free(&blob);
            ERROR("Failed to convert JSON blob to ucode value!\n");
            uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to convert JSON blob to ucode value!");
            return NULL;
        }
        orange_blob_free(&blob);

        return res;
    }

    return ucv_boolean_new(true);
}

void orange_ucode_publish_ubus_api(uc_vm_t * vm) {
    uc_value_t * scope = uc_vm_scope_get(vm);
    if (ucv_type(scope) != UC_OBJECT) {
        ERROR("ucode scope is not an object!\n");
        return;
    }

    uc_value_t * ubus_object = ucv_object_new(vm);
    if (ubus_object == NULL) {
        ERROR("Failed to create new ucode object!\n");
        return;
    }

    ucv_object_add(ubus_object, "call", ucv_cfunction_new("call", u_ubus_call));

    ucv_object_add(scope, "UBUS", ubus_object);
}

#endif