//
// Created by Riley J. Theriault (she/her) on 12/7/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_ORANGE_UCOBJECT_H
#define ORANGERPCD_ORANGE_UCOBJECT_H

#include <pthread.h>
#include <ucode/vm.h>

#include "orange_ucpolicy.h"
#include "utils/hashmap.h"
#include "rpc/orange_session.h"
#include "blobpack/orange_blob.h"

struct orange_ucobject {
    char * name;
    char * path;
    uc_vm_t vm;
    uc_value_t * exports;
    struct orange_hashmap functions;
    pthread_mutex_t lock;
};

struct orange_ucfunction_policy {
    orange_blob_offset_t name_offset;
    uc_type_t type;
    uint8_t flags;
};

struct orange_ucfunction {
    const char * name;
    uc_value_t * function;
    union {
        struct orange_ucfunction_policy * func_policy;
        struct orange_ucpolicy * policy;
    };
    size_t policy_size;
};

int orange_ucobject_init(struct orange_ucobject * self, char * name);
int orange_ucobject_load(struct orange_ucobject * self, const char * file, struct orange_blob * signatures);
int orange_ucobject_call(struct orange_ucobject * self, struct orange_session * session, const struct orange_blob_position * method,
                         const struct orange_blob_field * args, struct orange_blob * blob);
void orange_ucobject_free(struct orange_ucobject * self);


#endif //ORANGERPCD_ORANGE_UCOBJECT_H
