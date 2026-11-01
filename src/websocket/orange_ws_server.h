/** :ms-top-comment
* +-------------------------------------------------------------------------------+
* |                      ____                  _ _     _                          |
* |                     / ___|_      _____  __| (_)___| |__                       |
* |                     \___ \ \ /\ / / _ \/ _` | / __| '_ \                      |
* |                      ___) \ V  V /  __/ (_| | \__ \ | | |                     |
* |                     |____/ \_/\_/ \___|\__,_|_|___/_| |_|                     |
* |                                                                               |
* |               _____           _              _     _          _               |
* |              | ____|_ __ ___ | |__   ___  __| | __| | ___  __| |              |
* |              |  _| | '_ ` _ \| '_ \ / _ \/ _` |/ _` |/ _ \/ _` |              |
* |              | |___| | | | | | |_) |  __/ (_| | (_| |  __/ (_| |              |
* |              |_____|_| |_| |_|_.__/ \___|\__,_|\__,_|\___|\__,_|              |
* |                                                                               |
* |                       We design hardware and program it                       |
* |                                                                               |
* |               If you have software that needs to be developed or              |
* |                      hardware that needs to be designed,                      |
* |                               then get in touch!                              |
* |                                                                               |
* |                            info@swedishembedded.com                           |
* +-------------------------------------------------------------------------------+
*
*                       This file is part of TheBoss Project
*
* FILE ............... src/orange_ws_server.h
* AUTHOR ............. Martin K. Schröder
* VERSION ............ Not tagged
* DATE ............... 2019-05-26
* GIT ................ https://github.com/mkschreder/orangerpcd
* WEBSITE ............ http://swedishembedded.com
* LICENSE ............ Swedish Embedded Open Source License
*
*          Copyright (C) 2014-2019 Martin Schröder. All rights reserved.
*
* Permission is hereby granted, free of charge, to any person obtaining a copy of
* this software and associated documentation files (the "Software"), to deal in
* the Software without restriction, including without limitation the rights to
* use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
* the Software, and to permit persons to whom the Software is furnished to do so,
* subject to the following conditions:
*
* The above copyright notice and this text, in full, shall be included in all
* copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
* FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
* COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
* IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
* CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
**/
#pragma once

#include "../rpc/orange_server.h"
#include "../utils/json_check.h"

struct lws_context;
struct orange_srv_ws {
    struct lws_context *ctx;
    struct lws_protocols *protocols;
    //struct avl_tree clients;
    //struct blob buf;
    const struct orange_server_api *api;
    bool shutdown;
    pthread_t thread;

    pthread_mutex_t lock;
    pthread_mutex_t qlock;

    pthread_cond_t rx_signal;
    pthread_cond_t tx_signal;

    const char *www_root;
    void *user_data;
    JSON_check jc;

    struct orange_hashmap * clients;

    uint64_t rx_window_tracker;
    uint64_t rx_window_tracker_last_reset;
    pthread_mutex_t rx_window_lock;
    bool logged_overload;

    uint64_t timeout;
};

#define MAX_RX_WINDOW 120
#define MAX_CLIENT_RX_WINDOW 80
#define RX_WINDOW_RESET_INTERVAL 5

#define RX_QUEUE_SIZE_LIMIT 128
#define TX_QUEUE_SIZE_LIMIT 128

struct orange_srv_ws_client {
    uint64_t peer_id;
    struct list_head rx_queue;
    uint64_t rx_queue_size;

    struct list_head tx_queue;
    uint64_t tx_queue_size;

    struct lws * wsi;

    char * rx_buffer;
    size_t rx_buffer_start;

    bool disconnect;

    uint64_t rx_window_tracker;
    uint64_t rx_window_tracker_last_reset;

    pthread_mutex_t lock;
};

#define CLIENT_RX_BUFFER_SIZE 16384
#define CLIENT_RX_BUFFER_TAIL_PADDING 1024

struct orange_srv_ws_frame {
    struct list_head list;
    uint8_t *buf;
    int len;
    int sent_count;
};

orange_server_t orange_ws_server_new(const char *www_root); 

