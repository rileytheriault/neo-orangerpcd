//
// Created by Riley J. Theriault (she/her) on 12/7/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_ORANGE_UCOBJECT_H
#define ORANGERPCD_ORANGE_UCOBJECT_H

#include <ucode/vm.h>

#include "rpc/orange_session.h"
#include "blobpack/orange_blob.h"

struct orange_ucobject {
    char * name;
    char * path;
    uc_vm_t vm;
    uc_value_t * exports;
    struct orange_blob signature;
    pthread_mutex_t lock;
};

int orange_ucobject_init(struct orange_ucobject * self, char * name);
int orange_ucobject_load(struct orange_ucobject * self, const char * file, struct orange_blob * signatures);
int orange_ucobject_call(struct orange_ucobject * self, struct orange_session * session, const char * method,
                         const struct orange_blob_field * args, struct orange_blob * blob);
void orange_ucobject_free(struct orange_ucobject * self);


#endif //ORANGERPCD_ORANGE_UCOBJECT_H
