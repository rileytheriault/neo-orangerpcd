//
// Created by Riley J. Theriault (she/her) on 12/7/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_ORANGE_UCODE_H
#define ORANGERPCD_ORANGE_UCODE_H

#include <ucode/vm.h>

#include <blobpack/orange_blob.h>

int orange_ucode_ucv_to_blob(struct uc_value * val, struct orange_blob * blob);
int orange_ucode_blob_field_to_ucv(uc_vm_t * vm, const struct orange_blob_field * field, uc_value_t ** out);

struct orange_session * orange_ucode_get_session(uc_vm_t * vm);

#endif //ORANGERPCD_ORANGE_UCODE_H
