//
// Created by Riley J. Theriault (she/her) on 10/28/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_STRING_H
#define ORANGERPCD_STRING_H

#include <stddef.h>

struct orange_string {
    char * ptr;
    size_t len;
};

int orange_string_init(struct orange_string * self, const char * str);
void orange_string_free(struct orange_string * self);

#endif //ORANGERPCD_STRING_H
