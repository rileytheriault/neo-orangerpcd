//
// Created by Riley J. Theriault (she/her) on 12/17/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_ORANGE_GROUP_H
#define ORANGERPCD_ORANGE_GROUP_H

// ReSharper disable once CppUnusedIncludeDirective
#include <grp.h>
#include <uci.h>
#include <pthread.h>

#include "orange_acl.h"

struct orange_group {
    gid_t gid;
    char * group_name;
    struct orange_acl permissions;
    pthread_mutex_t lock;
};

struct __attribute__((aligned(8))) orange_group_id {
    gid_t gid;
};

int orange_group_name_to_gid(const char * group_name, gid_t * out);

int orange_group_init(struct orange_group * self, gid_t gid, const char * name);
void orange_group_free(struct orange_group * self);

int orange_group_load_config(struct orange_group * self, const struct uci_section * section, const char * acl_directory);

#endif //ORANGERPCD_ORANGE_GROUP_H
