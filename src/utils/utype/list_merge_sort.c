//
// Created by Riley J. Theriault (she/her) on 12/29/26.
// Email: rileyjtheriault@gmail.com
//

#include "utils/utype/list_merge_sort.h"

#include "utils/utype/list_utils.h"

static void list_front_back_split(const struct list_head * head,
                                  struct list_head * front,
                                  struct list_head * back) {
    INIT_LIST_HEAD(front);
    INIT_LIST_HEAD(back);
    if (list_empty(head)) {
        return;
    }
    const size_t count = list_size(head);
    const size_t front_len = (count + 1) / 2;
    size_t i = 0;
    while (!list_empty(head)) {
        struct list_head * node = head->next;
        if (i < front_len) {
            list_move_tail(node, front);
        } else {
            list_move_tail(node, back);
        }
        i++;
    }
}

static void list_sorted_merge(struct list_head * dst,
                              const struct list_head * left,
                              const struct list_head * right,
                              const list_cmp_fn cmp) {
    INIT_LIST_HEAD(dst);
    while (!list_empty(left) && !list_empty(right)) {
        struct list_head * l = left->next;
        struct list_head * r = right->next;
        if (cmp(l, r) <= 0) {
            list_move_tail(l, dst);
        } else {
            list_move_tail(r, dst);
        }
    }
    while (!list_empty(left)) {
        list_move_tail(left->next, dst);
    }
    while (!list_empty(right)) {
        list_move_tail(right->next, dst);
    }
}

void list_merge_sort(struct list_head * head, const list_cmp_fn cmp) {
    if (list_empty(head) || head->next->next == head) {
        return;
    }

    struct list_head a;
    struct list_head b;
    list_front_back_split(head, &a, &b);

    list_merge_sort(&a, cmp);
    list_merge_sort(&b, cmp);

    list_sorted_merge(head, &a, &b, cmp);
}