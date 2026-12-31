//
// Created by Riley J. Theriault (she/her) on 12/4/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_SHARED_UCI_H
#define ORANGERPCD_SHARED_UCI_H

#include <uci.h>
#include <pthread.h>

#include "rpc/orange_session.h"
#include "blobpack/orange_blob.h"

extern pthread_mutex_t g_uci_lock;

int orange_uci_load_config(const char * config, struct orange_blob * blob, struct orange_session /* nullable */ * session);
int orange_uci_configs(struct orange_blob * blob, struct orange_session /* nullable */ * session);
int orange_uci_modify_sections(const char * config_name, const struct orange_blob_field * modified_config,
                               bool exist_ok, bool create_if_not_exist, struct orange_session /* nullable */ * session);
int orange_uci_delete_sections(const char * config_name, const struct orange_blob_field * deleted_config,
                               struct orange_session /* nullable */ * session);
int orange_uci_commit(const char * config_name, bool overwrite, struct orange_session /* nullable */ * session);

#endif //ORANGERPCD_SHARED_UCI_H
