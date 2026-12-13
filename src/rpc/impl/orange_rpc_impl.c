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

int orange_rpc_impl_publish_apis(struct orange_hashmap * method_map) {
    int ret = 0;
    ret |= orange_rpc_impl_publish_ping_api(method_map);
#ifdef ORANGE_WITH_IWINFO
    ret |= orange_rpc_impl_publish_iwinfo_api(method_map);
#endif
    ret |= orange_rpc_impl_publish_system_api(method_map);
    ret |= orange_rpc_impl_publish_uci_api(method_map);
    ret |= orange_rpc_impl_publish_orange_api(method_map);
    return ret;
}
