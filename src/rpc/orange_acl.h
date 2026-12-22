//
// Created by Riley J. Theriault (she/her) on 11/5/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_ORANGE_ACL_H
#define ORANGERPCD_ORANGE_ACL_H

#include "blobpack/orange_blob.h"
#include "../../include/utils/utype/avl.h"

struct orange_acl {
    struct avl_tree acl_scopes;
};

void orange_acl_init(struct orange_acl * self);
void orange_acl_free(struct orange_acl * self);

int orange_acl_grant(struct orange_acl * self, const char * scope, const char * object,
                     const char * method, const char * permissions);
int orange_acl_revoke(const struct orange_acl * self, const char * scope, const char * object,
                      const char * method, const char * permissions);

int orange_acl_access(const struct orange_acl * self, const char * scope, const char * object,
                      const char * method, const char * permissions, bool * result);

int orange_acl_load_file(struct orange_acl * self, const char * acl_path);
int orange_acl_load(struct orange_acl * self, const char * directory,
                    size_t directory_len, const char * acl_name);

void orange_acl_to_blob(const struct orange_acl * self, struct orange_blob * blob);

#endif //ORANGERPCD_ORANGE_ACL_H
