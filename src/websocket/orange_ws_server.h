/** :ms-top-comment
*
* REWRITTEN BY: Riley J. Theriault (she/her)
* EMAIL: rileyjtheriault@gmail.com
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

#include <pthread.h>

#include "orange_server.h"
#include "utils/json_check.h"

#define ORANGE_WS_MAX_RX_WINDOW 120
#define ORANGE_WS_MAX_CLIENT_RX_WINDOW 60
#define ORANGE_WS_RX_WINDOW_RESET_INTERVAL 5

#define ORANGE_WS_RX_QUEUE_SIZE_LIMIT 128
#define ORANGE_WS_TX_QUEUE_SIZE_LIMIT 128

#define ORANGE_WS_MAX_CLIENTS 64
#define ORANGE_WS_CLIENT_RX_BUFFER_SIZE 16384

#define ORANGE_WS_MAX_WS_FRAME_SIZE 262144
#define ORANGE_WS_WS_MTU_SIZE 1500

struct lws_context;
struct orange_srv_ws {
    struct lws_context * ctx;
    struct lws_protocols * protocols;
    const struct orange_server_api * api;
    bool shutdown;
    pthread_t thread;

    pthread_mutex_t lock;
    pthread_mutex_t qlock;

    pthread_cond_t rx_signal;

    void * user_data;
    JSON_check jc;

    struct orange_hashmap * clients;

    uint64_t rx_window_tracker;
    uint64_t rx_window_tracker_last_reset;
    pthread_mutex_t rx_window_lock;
    bool logged_overload;

    uint64_t timeout;
};

struct orange_srv_ws_client {
    uint64_t peer_id;
    char * ip_address;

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

struct __attribute__((aligned(8))) orange_srv_ws_client_ptr {
    struct orange_srv_ws_client * client;
};

struct orange_srv_ws_frame {
    struct list_head list;
    uint8_t * buffer;
    size_t length;
    size_t sent_bytes;
    uint8_t jsonrpc_flags;
};

orange_server_t orange_ws_server_new();

