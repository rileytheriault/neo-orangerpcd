//
// Created by Riley J. Theriault (she/her) on 12/16/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_ORANGE_USOCK_SERVER_H
#define ORANGERPCD_ORANGE_USOCK_SERVER_H

#include "rpc/orange.h"

int orange_usock_server_start(struct orange * ctx, const char * socket_path);
void orange_usock_server_stop();

#endif //ORANGERPCD_ORANGE_USOCK_SERVER_H
