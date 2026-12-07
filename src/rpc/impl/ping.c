//
// Created by Riley J. Theriault (she/her) on 12/2/26.
// Email: rileyjtheriault@gmail.com
//

#include "ping.h"

#include "orange_rpc_impl.h"

static int r_juci_ping(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
                       const struct orange_blob_field * args, struct orange_blob * blob) {
    orange_blob_put_string(blob, "result");
    const orange_blob_offset_t table = orange_blob_open_table(blob);

    orange_blob_put_string(blob, "live");
    orange_blob_put_bool(blob, true);

    orange_blob_close_table(blob, table);

    return 0;
}

int orange_rpc_impl_publish_ping_api(struct orange_hashmap * method_map) {
    int ret = 0;
    ret |= orange_rpc_impl_publish_method(method_map, "/juci/ping", "send", r_juci_ping);
    return ret;
}