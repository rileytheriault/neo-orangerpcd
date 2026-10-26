//
// Created by riley on 10/25/26.
//

#ifndef ORANGERPCD_ORANGE_LUA_WORKER_H
#define ORANGERPCD_ORANGE_LUA_WORKER_H

#include <utype/list.h>

#include <pthread.h>
#include "orange_luaobject.h"
#include "orange_server.h"
#include "orange_session.h"

struct orange_lua_task {
    struct list_head list;
    struct orange_session session;
    char * object_name;
    char * method_name;
    struct orange_message * call_message;
    const struct blob_field * args;
    struct orange_jsonrpc_response * jsonrpc_response;
};

struct orange_lua_worker {
    struct avl_tree objects;

    pthread_t thread;
    pthread_mutex_t queue_lock;
    pthread_cond_t task_ready;

    orange_server_t websocket_server;

    struct list_head pending_task_queue;
    size_t pending_tasks;

    char * plugin_path;

    bool shutdown;
};

#define TASK_LIST_CAPACITY 256
#define NUM_ORANGE_LUA_WORKER_THREADS 20

int orange_lua_worker_init(struct orange_lua_worker ** out, orange_server_t websocket_server, const char * plugin_path);
int orange_lua_worker_delete(struct orange_lua_worker ** self);

int orange_lua_worker_create_task(struct orange_lua_worker ** self, struct orange_session * session, const char * object_name, const char * method_name,
    struct orange_message * call_message, const struct blob_field * args, struct orange_jsonrpc_response * response);

#endif //ORANGERPCD_ORANGE_LUA_WORKER_H
