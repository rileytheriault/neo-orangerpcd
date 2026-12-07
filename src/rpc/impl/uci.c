//
// Created by Riley J. Theriault (she/her) on 12/4/26.
// Email: rileyjtheriault@gmail.com
//

#include "uci.h"
#include "shared/uci.h"

#include "orange_rpc_impl.h"

static int r_uci_configs(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
                         const struct orange_blob_field * args, struct orange_blob * blob) {
    if (orange_blob_put_string(blob, "result") == NULL) {
        return -1;
    }

    if (orange_uci_configs(blob, session) != 0) {
        return -1;
    }

    return 0;
}

static int r_uci_get(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
                     const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "config", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }
    };

    if (orange_blob_field_parse_table_values(args, policy, 1) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

    const char * config = orange_blob_field_get_string(policy[0].value);

    if (orange_blob_put_string(blob, "result") == NULL) {
        return -1;
    }

    const int ret = orange_uci_load_config(config, blob, session);

    if (ret == 1) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_ACCESS_DENIED);
        return 1;
    }

    return ret;
}

static int r_uci_set(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
                     const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "config", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true },
        { .name = "values", .type = ORANGE_BLOB_FIELD_TABLE, .value = NULL, .required = true }
    };

    if (orange_blob_field_parse_table_values(args, policy, 2) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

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

static int r_uci_add(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
                     const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "config", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true },
        { .name = "exist_ok", .type = ORANGE_BLOB_FIELD_BOOL, .value = NULL, .required = true },
        { .name = "values", .type = ORANGE_BLOB_FIELD_TABLE, .value = NULL, .required = true }
    };

    if (orange_blob_field_parse_table_values(args, policy, 3) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

    const char * config = orange_blob_field_get_string(policy[0].value);
    const bool exist_ok = orange_blob_field_get_bool(policy[1].value);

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

static int r_uci_delete(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
                        const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "config", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true },
        { .name = "values", .type = ORANGE_BLOB_FIELD_TABLE, .value = NULL, .required = true }
    };

    if (orange_blob_field_parse_table_values(args, policy, 2) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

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

static int r_uci_commit(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
                        const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "config", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true },
        { .name = "overwrite", .type = ORANGE_BLOB_FIELD_BOOL, .value = NULL, .required = false }
    };

    if (orange_blob_field_parse_table_values(args, policy, 1) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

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

int orange_rpc_impl_publish_uci_api(struct orange_hashmap * method_map) {
    int ret = 0;
    ret |= orange_rpc_impl_publish_method(method_map, "/uci", "configs", r_uci_configs);
    ret |= orange_rpc_impl_publish_method(method_map, "/uci", "get", r_uci_get);
    ret |= orange_rpc_impl_publish_method(method_map, "/uci", "set", r_uci_set);
    ret |= orange_rpc_impl_publish_method(method_map, "/uci", "add", r_uci_add);
    ret |= orange_rpc_impl_publish_method(method_map, "/uci", "delete", r_uci_delete);
    ret |= orange_rpc_impl_publish_method(method_map, "/uci", "commit", r_uci_commit);
    return ret;
}