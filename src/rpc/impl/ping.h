//
// Created by Riley J. Theriault (she/her) on 12/2/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_RPC_IMPL_PING_H
#define ORANGERPCD_RPC_IMPL_PING_H

#include "utils/hashmap.h"
#include "blobpack/orange_blob.h"

int orange_rpc_impl_publish_ping_api(struct orange_hashmap * method_map, struct orange_blob * signatures);

#endif //ORANGERPCD_RPC_IMPL_PING_H
