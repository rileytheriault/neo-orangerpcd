//
// Created by Riley J. Theriault (she/her) on 12/20/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_ORANGE_USOCK_CLIENT_H
#define ORANGERPCD_ORANGE_USOCK_CLIENT_H

#include "utils/utype/list.h"
#include "blobpack/orange_blob.h"

struct orange_usock_client {
    int fd;
    struct list_head responses;
};

struct orange_usock_response {
    struct list_head _list;
    struct orange_blob _blob;
    const struct orange_blob_field * message;
};

int orange_usock_client_connect(struct orange_usock_client * self, const char * socket_path);
void orange_usock_client_disconnect(struct orange_usock_client * self);

void orange_usock_response_free(struct orange_usock_response ** response);

struct orange_usock_response * orange_usock_client_call(struct orange_usock_client * self, const char * object,
                                                        const char * method, const struct orange_blob_field /* nullable */ * args);

struct orange_usock_response * orange_usock_client_list(struct orange_usock_client * self, const char /* nullable */ * filter);


#endif //ORANGERPCD_ORANGE_USOCK_CLIENT_H
