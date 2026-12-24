//
// Created by Riley J. Theriault (she/her) on 12/4/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_RPC_IMPL_SYSTEM_H
#define ORANGERPCD_RPC_IMPL_SYSTEM_H

#include "utils/hashmap.h"
#include "blobpack/orange_blob.h"

int orange_rpc_impl_publish_system_api(struct orange_hashmap * method_map, struct orange_blob * signatures);

#endif //ORANGERPCD_RPC_IMPL_SYSTEM_H
