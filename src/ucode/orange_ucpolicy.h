//
// Created by Riley J. Theriault (she/her) on 12/9/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_ORANGE_UCPOLICY_H
#define ORANGERPCD_ORANGE_UCPOLICY_H

#include <stdint.h>
#include <ucode/vm.h>
#include "blobpack/orange_blob.h"
#include "rpc/orange_session.h"

static const char * orange_uctype_to_str(const uc_type_t type) {
    switch (type) {
        case UC_NULL: return "null";
        case UC_INTEGER: return "integer";
        case UC_BOOLEAN: return "boolean";
        case UC_STRING: return "string";
        case UC_DOUBLE: return "double";
        case UC_ARRAY: return "array";
        case UC_OBJECT: return "object";
        default: return "unknown";
    }
}

#define ORANGE_UCPOLICY_REQUIRED 0x80
#define ORANGE_UCPOLICY_FOUND 0x40
#define ORANGE_UCPOLICY_OPTIONAL 0x20

struct orange_ucpolicy {
    const char * name;
    uc_type_t type;
    uc_value_t * value;
    uint8_t flags;
};

int orange_ucpolicy_check_args(const char * fname, uc_vm_t * vm, size_t nargs, struct orange_ucpolicy * policy, size_t policy_size);
int orange_ucpolicy_check(const char * fname, const char * object, uc_value_t * args,
                          struct orange_blob * blob, struct orange_session * session,
                          struct orange_ucpolicy * policy, size_t policy_size);

#endif //ORANGERPCD_ORANGE_UCPOLICY_H
