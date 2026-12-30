//
// Created by Riley J. Theriault (she/her) on 12/13/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_SHARED_UBUS_H
#define ORANGERPCD_SHARED_UBUS_H

#ifdef ORANGE_WITH_UBUS

#include <libubox/blob.h>

#include "blobpack/orange_blob.h"

int orange_blob_field_to_ubox_blob(const struct orange_blob_field * field, struct blob_buf * blob, const char * name);
int orange_ubox_blob_attr_to_blob(struct blob_attr * attr, struct orange_blob * blob);

#endif

#endif //ORANGERPCD_SHARED_UBUS_H