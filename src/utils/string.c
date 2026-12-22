//
// Created by Riley J. Theriault (she/her) on 10/28/26.
// Email: rileyjtheriault@gmail.com
//

#include "utils/string.h"

#include <stdlib.h>
#include <string.h>

#include "internal.h"

int orange_string_new(struct orange_string ** self, const char /* nullable */ * str) {
    if (self == NULL) {
        ERROR("Param is null!\n");
        return -1;
    }

    struct orange_string * string = calloc(1, sizeof(struct orange_string));
    if (string == NULL) {
        ERROR("Failed to allocate string!\n");
        return -1;
    }

    if (str != NULL) {
        string->len = strlen(str);
        string->ptr = calloc(1, string->len + 1);
        if (string->ptr == NULL) {
            ERROR("Failed to allocate string buffer!\n");
            return -1;
        }

        strcpy(string->ptr, str);
    }

    *self = string;

    return 0;
}

int orange_string_delete(struct orange_string ** self) {
    if (self == NULL || *self == NULL) {
        ERROR("Param is null!\n");
        return -1;
    }

    struct orange_string * string = *self;

    free(string->ptr);
    string->ptr = NULL;

    string->len = 0;

    free(string);
    *self = NULL;

    return 0;
}

int orange_string_init(struct orange_string * string, const char * str) {
    if (string == NULL || str == NULL) {
        ERROR("Param is null!\n");
        return -1;
    }

    string->len = strlen(str);
    string->ptr = calloc(1, string->len + 1);
    if (string->ptr == NULL) {
        ERROR("Failed to allocate string buffer!\n");
        return -1;
    }

    strcpy(string->ptr, str);

    return 0;
}

int orange_string_free_wrapper(struct orange_string ** self) {
    if (self == NULL || *self == NULL) {
        return -1;
    }

    free(*self);
    *self = NULL;

    return 0;
}
