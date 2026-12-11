//
// Created by Riley J. Theriault (she/her) on 10/25/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_ORANGE_LUA_WORKER_H
#define ORANGERPCD_ORANGE_LUA_WORKER_H

#include <pthread.h>

#include "config.h"

#include "utils/hashmap.h"
#include "utils/utype/list.h"
#include "rpc/orange_session.h"
#include "websocket/orange_server.h"

struct orange_rpc_task {
    struct list_head list;
    struct orange_session session;
    char * object_name;
    char * method_name;
    struct orange_blob * args_blob;
    const struct orange_blob_field * args;
    struct orange_jsonrpc_response * jsonrpc_response;
};

struct orange_rpc_worker {
    struct orange * ctx;

    struct orange_hashmap c_impl_map;
#ifdef ORANGE_WITH_LUA
    struct orange_hashmap lua_plugins;
#endif
#ifdef ORANGE_WITH_UCODE
    struct orange_hashmap ucode_plugins;
#endif
    struct orange_blob plugin_signatures;

    pthread_mutex_t lock;
    pthread_cond_t task_ready;

    orange_server_t websocket_server;

    struct list_head task_queue;
    size_t pending_tasks;

    char * plugin_path;

    bool shutdown;
    uint64_t timeout;

    struct list_head threads;
};

struct orange_rpc_thread {
    struct list_head list;
    uint32_t tid;
    struct orange_rpc_worker * worker;
    pthread_t pthread;
    pthread_cond_t thread_shutdown;
};

#define TASK_LIST_CAPACITY 256
#define NUM_ORANGE_RPC_WORKER_THREADS 1

#define ORANGE_LUA_LOAD_OBJECTS_ON_DEMAND 0

int orange_rpc_worker_new(struct orange_rpc_worker ** out, orange_server_t websocket_server, struct orange * ctx, const char * plugin_path);
int orange_rpc_worker_delete(struct orange_rpc_worker ** self);

int orange_rpc_worker_create_task(struct orange_rpc_worker ** self, const struct orange_session * session, const char * object_name, const char * method_name,
    struct orange_blob * args_blob, const struct orange_blob_field * args, struct orange_jsonrpc_response * response);

#endif //ORANGERPCD_ORANGE_LUA_WORKER_H
