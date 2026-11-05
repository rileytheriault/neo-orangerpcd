//
// Created by Riley J. Theriault (she/her) on 10/28/26.
// Email: rileyjtheriault@gmail.com
//

#include "string.h"

#include <stdlib.h>
#include <string.h>

int orange_string_new(struct orange_string ** self, const char * NULLABLE str) {
    if (self == NULL) {
        return -1;
    }

    struct orange_string * string = calloc(1, sizeof(struct orange_string));
    if (string == NULL) {
        return -1;
    }

    if (str != NULL) {
        string->len = strlen(str);
        if (string->len == 0) {
            return -1;
        }

        string->ptr = calloc(1, string->len + 1);
        if (string->ptr == NULL) {
            return -1;
        }

        strcpy(string->ptr, str);
    }

    *self = string;

    return 0;
}

int orange_string_delete(struct orange_string ** self) {
    if (self == NULL || *self == NULL) {
        return -1;
    }

    struct orange_string * string = *self;

    if (string->ptr != NULL) {
        free(string->ptr);
        string->ptr = NULL;
    }

    string->len = 0;

    if (string != NULL) {
        free(string);
    }

    *self = NULL;

    return 0;
}

int orange_string_free_wrapper(struct orange_string ** self) {
    if (self == NULL || *self == NULL) {
        return -1;
    }

    if (*self != NULL) {
        free(*self);
        *self = NULL;
    }

    return 0;
}
