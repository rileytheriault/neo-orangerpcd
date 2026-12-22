//
// Created by Riley J. Theriault (she/her) on 12/2/26.
// Email: rileyjtheriault@gmail.com
//

#include "iwinfo.h"

#ifdef ORANGE_WITH_IWINFO
#ifdef ORANGE_WITH_IWINFO_RPC_IMPL

#include <iwinfo.h>
#include <pthread.h>

#include "shared/iwinfo.h"
#include "orange_rpc_impl.h"
#include "../../../include/crypto/sha256.h"

static int r_iwinfo_devices(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
                            const struct orange_blob_field * args, struct orange_blob * blob) {
    orange_blob_put_string(blob, "result");
    return orange_iwinfo_devices(blob);
}

static int r_iwinfo_info(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
                         const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "ifname", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }
    };

    if (orange_blob_field_parse_table_values(args, policy, 1) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

    const char * ifname = orange_blob_field_get_string(policy[0].value);

    orange_blob_put_string(blob, "result");
    return orange_iwinfo_info(ifname, blob);
}

static int r_iwinfo_scan(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
                         const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "ifname", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }
    };

    if (orange_blob_field_parse_table_values(args, policy, 1) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

    const char * ifname = orange_blob_field_get_string(policy[0].value);

    orange_blob_put_string(blob, "result");
    return orange_iwinfo_scan(ifname, blob);
}

static int r_iwinfo_assoclist(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
                              const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "ifname", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true },
        { .name = "mac", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = false }
    };

    if (orange_blob_field_parse_table_values(args, policy, 2) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

    const char * ifname = orange_blob_field_get_string(policy[0].value);
    const char * mac = policy[1].value != NULL ? orange_blob_field_get_string(policy[1].value) : NULL;

    orange_blob_put_string(blob, "result");
    return orange_iwinfo_assoclist(ifname, mac, blob);
}

static int r_iwinfo_freqlist(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
                             const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "ifname", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }
    };

    if (orange_blob_field_parse_table_values(args, policy, 1) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

    const char * ifname = orange_blob_field_get_string(policy[0].value);

    orange_blob_put_string(blob, "result");
    return orange_iwinfo_freqlist(ifname, blob);
}

static int r_iwinfo_txpowerlist(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
                                const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "ifname", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }
    };

    if (orange_blob_field_parse_table_values(args, policy, 1) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

    const char * ifname = orange_blob_field_get_string(policy[0].value);

    orange_blob_put_string(blob, "result");
    return orange_iwinfo_txpowerlist(ifname, blob);
}

static int r_iwinfo_countrylist(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
                                const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "ifname", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }
    };

    if (orange_blob_field_parse_table_values(args, policy, 1) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

    const char * ifname = orange_blob_field_get_string(policy[0].value);

    orange_blob_put_string(blob, "result");
    return orange_iwinfo_countrylist(ifname, blob);
}

static int r_iwinfo_survey(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
                           const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "ifname", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }
    };

    if (orange_blob_field_parse_table_values(args, policy, 1) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

    const char * ifname = orange_blob_field_get_string(policy[0].value);

    orange_blob_put_string(blob, "result");
    return orange_iwinfo_survey(ifname, blob);
}

static int r_iwinfo_phyname(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
                            const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "section", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }
    };

    if (orange_blob_field_parse_table_values(args, policy, 1) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

    const char * section = orange_blob_field_get_string(policy[0].value);

    pthread_mutex_lock(&g_iwinfo_lock);

    const orange_blob_offset_t table = orange_blob_check_open_table(blob, "result", table, error);

    const char * const backends[] = {
        "nl80211",
        "madwifi",
        "wl"
    };

    for (size_t i = 0; i < ARRAY_SIZE(backends); ++i) {
        const struct iwinfo_ops * iwinfo = iwinfo_backend_by_name(section);
        if (iwinfo == NULL || iwinfo->lookup_phy == NULL) {
            continue;
        }

        char buf[IWINFO_BUFSIZE] = { 0 };
        if (iwinfo->lookup_phy(section, buf) == 0) {
            orange_blob_check_put_string(blob, "phyname", buf, error);
            goto end;
        }
    }

end:
    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    orange_blob_close_table(blob, table);

    return 0;

error:
    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return -1;
}

int orange_rpc_impl_publish_iwinfo_api(struct orange_hashmap * method_map) {
    int ret = 0;
    ret |= orange_rpc_impl_publish_method(method_map, "/iwinfo", "devices", r_iwinfo_devices);
    ret |= orange_rpc_impl_publish_method(method_map, "/iwinfo", "info", r_iwinfo_info);
    ret |= orange_rpc_impl_publish_method(method_map, "/iwinfo", "scan", r_iwinfo_scan);
    ret |= orange_rpc_impl_publish_method(method_map, "/iwinfo", "assoclist", r_iwinfo_assoclist);
    ret |= orange_rpc_impl_publish_method(method_map, "/iwinfo", "freqlist", r_iwinfo_freqlist);
    ret |= orange_rpc_impl_publish_method(method_map, "/iwinfo", "txpowerlist", r_iwinfo_txpowerlist);
    ret |= orange_rpc_impl_publish_method(method_map, "/iwinfo", "countrylist", r_iwinfo_countrylist);
    ret |= orange_rpc_impl_publish_method(method_map, "/iwinfo", "survey", r_iwinfo_survey);
    ret |= orange_rpc_impl_publish_method(method_map, "/iwinfo", "phyname", r_iwinfo_phyname);
    return ret;
}

#endif
#endif