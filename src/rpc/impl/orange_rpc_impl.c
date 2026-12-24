//
// Created by Riley J. Theriault (she/her) on 12/2/26.
// Email: rileyjtheriault@gmail.com
//

#include "orange_rpc_impl.h"

#include "iwinfo.h"
#include "orange.h"
#include "ping.h"
#include "system.h"
#include "uci.h"

int orange_rpc_impl_publish_apis(struct orange_hashmap * method_map, struct orange_blob * signatures) {
    int ret = 0;
    ret |= orange_rpc_impl_publish_ping_api(method_map, signatures);
#ifdef ORANGE_WITH_IWINFO
    ret |= orange_rpc_impl_publish_iwinfo_api(method_map, signatures);
#endif
    ret |= orange_rpc_impl_publish_system_api(method_map, signatures);
    ret |= orange_rpc_impl_publish_uci_api(method_map, signatures);
    ret |= orange_rpc_impl_publish_orange_api(method_map, signatures);
    return ret;
}

int orange_rpc_impl_publish_method(struct orange_hashmap * method_map, const struct orange_rpc_object * object, const char * method_name,
                                   int (*call)(const struct orange_rpc_method * id, struct orange * ctx, struct orange_session * session,
                                               const struct orange_blob_policy /* nullable */ * policy, struct orange_blob * blob),
                                   const struct orange_blob_policy /* nullable */ * policy) {
    const struct orange_blob_field * field = orange_blob_put_string(object->signatures, method_name);
    const orange_blob_offset_t name_offset = orange_blob_field_to_offset(object->signatures, field);
    const orange_blob_offset_t sig_table = orange_blob_open_table(object->signatures);
    size_t policy_size;
    struct orange_rpc_impl_policy * impl_policy;
    if (policy != NULL && !(policy[0].flags & ORANGE_BLOB_POLICY_END_FLAG)) {
        for (policy_size = 1; !(policy[policy_size].flags & ORANGE_BLOB_POLICY_END_FLAG); ++policy_size) {

        }
        if ((impl_policy = calloc(policy_size, sizeof(struct orange_rpc_impl_policy))) == NULL) {
            ERROR("Failed to allocate memory for policy!\n");
            return -1;
        }
        for (size_t i = 0; i < policy_size; ++i) {
            struct orange_rpc_impl_policy * p = &impl_policy[i];
            field = orange_blob_put_string(object->signatures, policy[i].name);
            p->name_offset = orange_blob_field_to_offset(object->signatures, field);
            const char * typename = orange_blob_field_type_to_str(policy[i].type, policy[i].flags);
            orange_blob_put_string(object->signatures, typename);
            p->type = policy[i].type;
            p->flags = policy[i].flags;
        }
    } else {
        policy_size = 0;
        impl_policy = NULL;
    }
    orange_blob_close_table(object->signatures, sig_table);
    const struct orange_rpc_method id = {
        .blob = object->signatures,
        .object_name = object->name_offset,
        .method_name = name_offset
    };
    const struct orange_rpc_impl impl = { .call = call, .impl_policy = impl_policy, .policy_size = policy_size };
    size_t idx;
    if (orange_hashmap_emplace(method_map, &id, &impl, &idx) != 0) {
        ERROR("Failed to add %s %s to C implementation hashmap!\n", object->name, method_name);
        return -1;
    }
    return 0;
}