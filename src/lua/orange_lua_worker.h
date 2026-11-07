//
// Created by Riley J. Theriault (she/her) on 10/25/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_ORANGE_LUA_WORKER_H
#define ORANGERPCD_ORANGE_LUA_WORKER_H

#include <utype/list.h>

#include <pthread.h>
#include "orange_luaobject.h"
#include "../rpc/orange_server.h"
#include "../rpc/orange_session.h"
#include "../utils/hashmap.h"

struct orange_lua_task {
    struct list_head list;
    struct orange_session session;
    char * object_name;
    char * method_name;
    struct orange_message * call_message;
    const struct orange_blob_field * args;
    struct orange_jsonrpc_response * jsonrpc_response;
};

struct orange_lua_worker {
    struct avl_tree objects;

    struct orange_hashmap * plugins;
    struct orange_blob plugin_signatures;

    pthread_t thread;
    pthread_mutex_t queue_lock;
    pthread_cond_t task_ready;

    orange_server_t websocket_server;

    struct list_head pending_task_queue;
    size_t pending_tasks;

    char * plugin_path;

    bool shutdown;

    uint64_t timeout;
};

#define TASK_LIST_CAPACITY 256
#define NUM_ORANGE_LUA_WORKER_THREADS 1

#define ORANGE_LUA_LOAD_OBJECTS_ON_DEMAND 0

int orange_lua_worker_init(struct orange_lua_worker ** out, orange_server_t websocket_server, const char * plugin_path);
int orange_lua_worker_delete(struct orange_lua_worker ** self);

int orange_lua_worker_create_task(struct orange_lua_worker ** self, const struct orange_session * session, const char * object_name, const char * method_name,
    struct orange_message * call_message, const struct orange_blob_field * args, struct orange_jsonrpc_response * response);

#endif //ORANGERPCD_ORANGE_LUA_WORKER_H
