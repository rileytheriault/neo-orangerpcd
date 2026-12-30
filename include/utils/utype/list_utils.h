//
// Created by Riley J. Theriault (she/her) on 12/29/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_LIST_UTILS_H
#define ORANGERPCD_LIST_UTILS_H

#include "list.h"

static size_t list_size(const struct list_head * list) {
    size_t count = 0;
    struct list_head * pos;
    list_for_each(pos, list) {
        count++;
    }
    return count;
}

#endif //ORANGERPCD_LIST_UTILS_H
