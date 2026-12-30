//
// Created by Riley J. Theriault (she/her) on 12/29/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_LIST_MERGE_SORT_H
#define ORANGERPCD_LIST_MERGE_SORT_H

#include "list.h"

typedef int (*list_cmp_fn)(struct list_head * left, struct list_head * right);

void list_merge_sort(struct list_head * head, list_cmp_fn cmp);

#endif //ORANGERPCD_LIST_MERGE_SORT_H
