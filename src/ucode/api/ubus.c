//
// Created by Riley J. Theriault (she/her) on 12/10/26.
// Email: rileyjtheriault@gmail.com
//

#include "ubus.h"

#ifdef ORANGE_WITH_UBUS


#include "shared/ubus.h"

#include <libubus.h>
#include <libubox/blobmsg_json.h>

#include "blobpack/orange_blob.h"
#include "blobpack/orange_blob_json.h"
#include "ucode/orange_ucode.h"

#include "utils/internal.h"
#include "ucode/orange_ucpolicy.h"

struct ubus_result_data {
    struct orange_blob blob;
};

// ReSharper disable once CppParameterMayBeConstPtrOrRef
static void _ubus_cb(struct ubus_request * request, int type, // ReSharper disable once CppParameterMayBeConstPtrOrRef
                     struct blob_attr * message) {
    if (request == NULL) {
        return;
    }
    struct ubus_result_data * res = (struct ubus_result_data *)(request->priv);
    if (message == NULL) {
        const orange_blob_offset_t table = orange_blob_open_table(&res->blob);
        orange_blob_close_table(&res->blob, table);
        return;
    }

    struct blob_attr * attr = blobmsg_data(message);

    const orange_blob_offset_t table = orange_blob_open_table(&res->blob);
    struct blob_attr * pos;
    size_t len = blobmsg_data_len(message);
    __blob_for_each_attr(pos, attr, len) {
        if (orange_blob_put_string(&res->blob, blobmsg_name(pos)) == NULL) {
            return;
        }
        if (orange_ubox_blob_attr_to_blob(pos, &res->blob) != 0) {
            ERROR("Failed to convert libubox blob to orange blob!\n");
            orange_blob_reset(&res->blob);
            orange_blob_free(&res->blob);
            return;
        }
    }
    orange_blob_close_table(&res->blob, table);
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

    struct ubus_context * context = ubus_connect(NULL);
    if (context == NULL) {
        orange_blob_free(&blob);
        ERROR("Failed to connect to ubus!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to connect to ubus!");
        return NULL;
    }

    uint32_t id = 0;
    int ret = ubus_lookup_id(context, object, &id);

    if (ret != 0) {
        ubus_free(context);
        orange_blob_free(&blob);
        ERROR("Failed to lookup '%s': %s\n", object, ubus_strerror(ret));
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to lookup '%s': %s\n", object, ubus_strerror(ret));
        return NULL;
    }

    struct blob_buf b = { 0 };
    struct blob_attr * msg_data = NULL;

    if (blob_buf_init(&b, 0) != 0) {
        ubus_free(context);
        orange_blob_free(&blob);
        ERROR("Failed to init libubox blob buffer!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to init libubox blob buffer!");
        return NULL;
    }

    const struct orange_blob_field * key;
    const struct orange_blob_field * value;
    orange_blob_field_for_each_kv(orange_blob_field_first_child(orange_blob_head(&blob)), key, value) {
        if (orange_blob_field_to_ubox_blob(value, &b, orange_blob_field_get_string(key)) != 0) {
            blob_buf_free(&b);
            ubus_free(context);
            orange_blob_free(&blob);
            ERROR("Failed to convert orange blob to libubox blob!\n");
            uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to convert orange blob to libubox blob!");
            return NULL;
        }
    }
    orange_blob_free(&blob);

    msg_data = b.head;

    struct ubus_result_data result = { 0 };
    if (orange_blob_init(&result.blob, 0) != 0) {
        blob_buf_free(&b);
        ubus_free(context);
        ERROR("Failed to init blob buffer!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to init blob buffer!");
        return NULL;
    }
    ret = ubus_invoke(context, id, method, msg_data, _ubus_cb, &result, UBUS_TIMEOUT);

    blob_buf_free(&b);

    ubus_free(context);

    if (ret != 0) {
        orange_blob_free(&result.blob);
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "%s", ubus_strerror(ret));
        return NULL;
    }

    uc_value_t * res = NULL;
    if (orange_ucode_blob_field_to_ucv(vm, orange_blob_field_first_child(orange_blob_head(&result.blob)), &res) != 0) {
        orange_blob_free(&result.blob);
        ERROR("Failed to convert JSON blob to ucode value!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to convert JSON blob to ucode value!");
        return NULL;
    }
    orange_blob_free(&result.blob);

    return res;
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