//
// Created by Riley J. Theriault (she/her) on 12/12/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_RPC_IMPL_ORANGE_H
#define ORANGERPCD_RPC_IMPL_ORANGE_H

#include "utils/hashmap.h"
#include "blobpack/orange_blob.h"

int orange_rpc_impl_publish_orange_api(struct orange_hashmap * method_map, struct orange_blob * signatures);

#endif //ORANGERPCD_RPC_IMPL_ORANGE_H
