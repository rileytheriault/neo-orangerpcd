//
// Created by Riley J. Theriault (she/her) on 10/28/26.
// Email: rileyjtheriault@gmail.com
//

#include "utils/string.h"

#include <stdlib.h>
#include <string.h>

#include "internal.h"

int orange_string_init(struct orange_string * self, const char * str) {
    if (str == NULL) {
        return -1;
    }
    self->len = strlen(str);
    self->ptr = malloc(self->len + 1);
    if (self->ptr == NULL) {
        ERROR("Failed to allocate string buffer!\n");
        return -1;
    }
    memcpy(self->ptr, str, self->len);
    self->ptr[self->len] = '\0';
    return 0;
}

void orange_string_free(struct orange_string * self) {
    if (self == NULL) {
        return;
    }
    free(self->ptr);
    self->ptr = NULL;
    self->len = 0;
}