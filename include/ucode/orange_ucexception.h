//
// Created by Riley J. Theriault (she/her) on 12/10/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_ORANGE_UCEXCEPTION_H
#define ORANGERPCD_ORANGE_UCEXCEPTION_H

#include <stddef.h>
#include "ucode/vm.h"

#include "rpc/orange_session.h"

struct orange_ucexception {
    char * buffer;
    size_t buffer_size;
    char * offset;
};

int orange_ucexception_init(struct orange_ucexception * exception, size_t buffer_size);
void orange_ucexception_free(struct orange_ucexception * exception);

int orange_ucexception_check(struct orange_ucexception * exception, size_t n);
int orange_ucexception_put(struct orange_ucexception * exception, const char * fmt, ...);
int orange_ucexception_vput(struct orange_ucexception * exception, const char * fmt, va_list args);

struct orange_ucobject;
int orange_ucexception_get_stacktrace(const uc_vm_t * vm, struct orange_session * session,
                                      struct orange_blob * blob, const struct orange_ucobject * plugin,
                                      const char * type, const char * method);

#endif //ORANGERPCD_ORANGE_UCEXCEPTION_H
