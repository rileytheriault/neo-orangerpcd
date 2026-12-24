//
// Created by Riley J. Theriault (she/her) on 12/2/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_RPC_IMPL_IWINFO_H
#define ORANGERPCD_RPC_IMPL_IWINFO_H

#include "config.h"

#ifdef ORANGE_WITH_IWINFO
#ifdef ORANGE_WITH_IWINFO_RPC_IMPL

#include "utils/hashmap.h"
#include "blobpack/orange_blob.h"

int orange_rpc_impl_publish_iwinfo_api(struct orange_hashmap * method_map, struct orange_blob * signatures);

#endif
#endif

#endif //ORANGERPCD_RPC_IMPL_IWINFO_H
