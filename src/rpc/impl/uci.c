//
// Created by Riley J. Theriault (she/her) on 12/4/26.
// Email: rileyjtheriault@gmail.com
//

#include "uci.h"
#include "../../../include/shared/uci.h"

#include "orange_rpc_impl.h"

static const struct orange_blob_policy r_uci_config_policy[] = {
    { .name = "config", .type = ORANGE_BLOB_FIELD_STRING, .flags = ORANGE_BLOB_POLICY_REQUIRED },
    __ORANGE_BLOB_POLICY_END__
};

static const struct orange_blob_policy r_uci_config_values_policy[] = {
    { .name = "config", .type = ORANGE_BLOB_FIELD_STRING, .flags = ORANGE_BLOB_POLICY_REQUIRED },
    { .name = "values", .type = ORANGE_BLOB_FIELD_TABLE, .flags = ORANGE_BLOB_POLICY_REQUIRED },
    __ORANGE_BLOB_POLICY_END__
};

static const struct orange_blob_policy r_uci_config_values_existok_policy[] = {
    { .name = "config", .type = ORANGE_BLOB_FIELD_STRING, .flags = ORANGE_BLOB_POLICY_REQUIRED },
    { .name = "exist_ok", .type = ORANGE_BLOB_FIELD_BOOL, .flags = ORANGE_BLOB_POLICY_OPTIONAL },
    { .name = "values", .type = ORANGE_BLOB_FIELD_TABLE, .flags = ORANGE_BLOB_POLICY_REQUIRED },
    __ORANGE_BLOB_POLICY_END__
};

static const struct orange_blob_policy r_uci_config_overwrite_policy[] = {
    { .name = "config", .type = ORANGE_BLOB_FIELD_STRING, .flags = ORANGE_BLOB_POLICY_REQUIRED },
    { .name = "overwrite", .type = ORANGE_BLOB_FIELD_BOOL, .flags = ORANGE_BLOB_POLICY_OPTIONAL },
    __ORANGE_BLOB_POLICY_END__
};

static int r_uci_configs(const struct orange_rpc_method * id, struct orange * ctx, struct orange_session * session,
                         const struct orange_blob_policy * policy, struct orange_blob * blob) {
    orange_blob_put_string(blob, "result");
    return orange_uci_configs(blob, session);
}

static int r_uci_get(const struct orange_rpc_method * id, struct orange * ctx, struct orange_session * session,
                     const struct orange_blob_policy * policy, struct orange_blob * blob) {
    const char * config = orange_blob_field_get_string(policy[0].value);
    orange_blob_put_string(blob, "result");
    const int ret = orange_uci_load_config(config, blob, session);
    if (ret == 1) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_ACCESS_DENIED);
        return 1;
    }

    return ret;
}

static int r_uci_set(const struct orange_rpc_method * id, struct orange * ctx, struct orange_session * session,
                     const struct orange_blob_policy * policy, struct orange_blob * blob) {

    const char * config = orange_blob_field_get_string(policy[0].value);
    const int ret = orange_uci_modify_sections(config, policy[1].value, true, false, session);
    if (ret == 1) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_ACCESS_DENIED);
        return 1;
    }
    const orange_blob_offset_t table = orange_blob_check_open_table(blob, "result", table, error);
    orange_blob_check_put_bool(blob, "success", ret == 0, error);
    orange_blob_close_table(blob, table);
    return 0;
error:
    return -1;
}

static int r_uci_add(const struct orange_rpc_method * id, struct orange * ctx, struct orange_session * session,
                     const struct orange_blob_policy * policy, struct orange_blob * blob) {
    const char * config = orange_blob_field_get_string(policy[0].value);
    const bool exist_ok = policy[1].value != NULL ? orange_blob_field_get_bool(policy[1].value) : false;
    const int ret = orange_uci_modify_sections(config, policy[2].value, exist_ok, true, session);
    if (ret == 1) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_ACCESS_DENIED);
        return 1;
    }
    const orange_blob_offset_t table = orange_blob_check_open_table(blob, "result", table, error);
    orange_blob_check_put_bool(blob, "success", ret == 0, error);
    orange_blob_close_table(blob, table);
    return 0;
error:
    return -1;
}

static int r_uci_delete(const struct orange_rpc_method * id, struct orange * ctx, struct orange_session * session,
                        const struct orange_blob_policy * policy, struct orange_blob * blob) {
    const char * config = orange_blob_field_get_string(policy[0].value);
    const int ret = orange_uci_delete_sections(config, policy[1].value, session);
    if (ret == 1) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_ACCESS_DENIED);
        return 1;
    }
    const orange_blob_offset_t table = orange_blob_check_open_table(blob, "result", table, error);
    orange_blob_check_put_bool(blob, "success", ret == 0, error);
    orange_blob_close_table(blob, table);
    return 0;
error:
    return -1;
}

static int r_uci_commit(const struct orange_rpc_method * id, struct orange * ctx, struct orange_session * session,
                        const struct orange_blob_policy * policy, struct orange_blob * blob) {
    const char * config = orange_blob_field_get_string(policy[0].value);
    const bool overwrite = policy[1].value != NULL ? orange_blob_field_get_bool(policy[1].value) : false;
    const int ret = orange_uci_commit(config, overwrite, session);
    if (ret == 1) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_ACCESS_DENIED);
        return 1;
    }
    const orange_blob_offset_t table = orange_blob_check_open_table(blob, "result", table, error);
    orange_blob_check_put_bool(blob, "success", ret == 0, error);
    orange_blob_close_table(blob, table);
    return 0;
error:
    return -1;
}

int orange_rpc_impl_publish_uci_api(struct orange_hashmap * method_map, struct orange_blob * signatures) {
    struct orange_rpc_object object;
    orange_rpc_impl_start_object(&object, "/uci", signatures);
    int ret = 0;
    ret |= orange_rpc_impl_publish_method(method_map, &object, "configs", r_uci_configs, NULL);
    ret |= orange_rpc_impl_publish_method(method_map, &object, "get", r_uci_get, r_uci_config_policy);
    ret |= orange_rpc_impl_publish_method(method_map, &object, "set", r_uci_set, r_uci_config_values_policy);
    ret |= orange_rpc_impl_publish_method(method_map, &object, "add", r_uci_add, r_uci_config_values_existok_policy);
    ret |= orange_rpc_impl_publish_method(method_map, &object, "delete", r_uci_delete, r_uci_config_values_policy);
    ret |= orange_rpc_impl_publish_method(method_map, &object, "commit", r_uci_commit, r_uci_config_overwrite_policy);
    orange_rpc_impl_end_object(&object);
    return ret;
}