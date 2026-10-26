//
// Created by riley on 10/25/26.
//

#include "orange_lua_worker.h"

#include <dirent.h>
#include <unistd.h>
#include <utype/list.h>

#include "json_rpc.h"
#include "orange_server.h"
#include "util.h"
#include "utype/avl-cmp.h"

static void * _orange_lua_worker_thread(void * _self) {
    struct orange_lua_worker * self = (struct orange_lua_worker *)(_self);

    while (!self->shutdown) {
        pthread_mutex_lock(&self->queue_lock);

        while (!list_empty(&self->pending_task_queue)) {
            struct orange_lua_task * task = list_first_entry(&self->pending_task_queue, struct orange_lua_task, list);

            if (task == NULL) {
                ERROR("_orange_lua_worker_thread: Null task in queue!\n");
                pthread_exit(NULL);
                return NULL;
            }

            list_del_init(&task->list);
            self->pending_tasks--;

            pthread_mutex_unlock(&self->queue_lock);

            TRACE("_orange_lua_worker_thread: Processing task for %s method from %s object. Pending tasks: %zu\n", task->method_name, task->object_name, self->pending_tasks);

            struct avl_node * plugin_avl = avl_find(&self->objects, task->object_name);

            if (plugin_avl != NULL) {
                struct orange_luaobject * plugin = container_of(plugin_avl, struct orange_luaobject, avl);

                if (plugin != NULL) {
                    orange_luaobject_call(plugin, &task->session, task->method_name, task->args, &task->jsonrpc_response->message->buf);
                } else {
                    orange_blob_add_jsonrpc_error(&task->jsonrpc_response->message->buf, JSONRPC_ERROR_METHOD_NOT_FOUND);
                }
            } else {
                orange_blob_add_jsonrpc_error(&task->jsonrpc_response->message->buf, JSONRPC_ERROR_METHOD_NOT_FOUND);
            }

            //pthread_mutex_lock(&self->lock);

            if (orange_jsonrpc_response_complete(task->jsonrpc_response) != 0) {
                ERROR("_orange_lua_worker_thread: Failed to complete new JSON-RPC response!\n");

                pthread_mutex_lock(&self->queue_lock);

                continue;
            }

            if (orange_debug_level >= JUCI_DBG_TRACE){
                DEBUG("sending back: ");
                blob_field_dump_json(blob_field_first_child(blob_head(&task->jsonrpc_response->message->buf)));
            }

            orange_server_send(self->websocket_server, &task->jsonrpc_response->message);

            if (orange_jsonrpc_response_delete(&task->jsonrpc_response) != 0) {
                ERROR("_orange_lua_worker_thread: Failed to delete sent JSON-RPC response!\n");
            }

            if (orange_message_delete(&task->call_message) != 0) {
                ERROR("_orange_lua_worker_thread: Failed to delete calling message!\n");
            }

            if (task->method_name != NULL) {
                free(task->method_name);
            }

            if (task != NULL) {
                free(task);
            }

            pthread_mutex_lock(&self->queue_lock);
        }

        pthread_mutex_unlock(&self->queue_lock);

        usleep(10000);
    }

    pthread_exit(NULL);
    return NULL;
}

static int _orange_load_plugins(struct orange_lua_worker * self, const char * path, const char * base_path) {
    int rv = 0;
    if(!base_path) base_path = path;
    DIR *dir = opendir(path);
    if(!dir){
        ERROR("_orange_load_plugins: Could not open directory %s\n", path);
        return -ENOENT;
    }
    struct dirent *ent = 0;
    char fname[PATH_MAX];
    while((ent = readdir(dir))){
        if(strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) continue;

        snprintf(fname, PATH_MAX, "%s/%s", path, ent->d_name);

        if(ent->d_type == DT_DIR) {
            rv |= _orange_load_plugins(self, fname, base_path);
        } else  if(ent->d_type == DT_REG || ent->d_type == DT_LNK){
            // TODO: is there a better way to get filename without extension?
            char *ext = strrchr(fname, '.');
            if(!ext) continue;

            char *name = fname + strlen(base_path);
            int len = strlen(name);
            char *objname = alloca( len + 1 );
            assert(objname);
            strncpy(objname, name, len - strlen(ext));

            if(strcmp(ext, ".lua") != 0) continue;
            objname[len - strlen(ext)] = 0;

            struct avl_node *node = avl_find(&self->objects, objname);
            if(node) {
                ERROR("_orange_load_plugins: Trying to load plugin for object that already exists in the directory!\n");
                continue;
            }

            INFO("_orange_load_plugins: Loading plugin %s of %s at base %s\n", objname, fname, base_path);

            struct orange_luaobject *obj = orange_luaobject_new(objname);
            if(orange_luaobject_load(obj, fname) != 0){
                ERROR("_orange_load_plugins: Could not load plugin %s\n", fname);
                orange_luaobject_delete(&obj);
                continue;
            }

            // add to directory
            avl_insert(&self->objects, &obj->avl);
        }
    }
    closedir(dir);
    return rv;
}

int orange_lua_worker_init(struct orange_lua_worker ** out, const orange_server_t websocket_server, const char * plugin_path) {
    if (out == NULL) {
        ERROR("orange_lua_worker_init: Param is null!\n");
        return -1;
    }

    struct orange_lua_worker * worker = calloc(1, sizeof(struct orange_lua_worker));
    if (worker == NULL) {
        ERROR("orange_lua_worker_init: Failed to allocate lua worker!\n");
        return -1;
    }

    pthread_mutex_init(&worker->queue_lock, NULL);
    pthread_cond_init(&worker->task_ready, NULL);

    INIT_LIST_HEAD(&worker->pending_task_queue);

    worker->websocket_server = websocket_server;
    worker->shutdown = false;

    worker->plugin_path = strdup(plugin_path);
    if (worker->plugin_path == NULL) {
        ERROR("orange_lua_worker_init: Failed to strdup lua plugin path!\n");

        if (worker != NULL) {
            free(worker);
        }

        return -1;
    }

    avl_init(&worker->objects, avl_strcmp, false, NULL);

    _orange_load_plugins(worker, worker->plugin_path, NULL);

    for (size_t i = 0; i < NUM_ORANGE_LUA_WORKER_THREADS; ++i) {
        pthread_t pthread;

        pthread_create(&pthread, NULL, _orange_lua_worker_thread, worker);
    }

    *out = worker;

    return 0;
}

int orange_lua_worker_delete(struct orange_lua_worker ** self) {
    if (self == NULL || *self == NULL) {
        ERROR("orange_lua_worker_delete: Self is null!\n");
        return -1;
    }

    struct orange_lua_worker * worker = *self;

    pthread_mutex_lock(&worker->queue_lock);
    worker->shutdown = true;
    pthread_mutex_unlock(&worker->queue_lock);

    pthread_mutex_destroy(&worker->queue_lock);

    struct orange_luaobject *obj, *nobj;
    avl_remove_all_elements(&worker->objects, obj, avl, nobj) {
        orange_luaobject_delete(&obj);
    }

    list_del_init(&worker->pending_task_queue);

    if (worker != NULL) {
        free(worker);
    }

    *self = NULL;

    return 0;
}

int orange_lua_worker_create_task(struct orange_lua_worker ** self, struct orange_session * session, const char * object_name, const char * method_name,
    struct orange_message * call_message, const struct blob_field * args, struct orange_jsonrpc_response * response) {

    if (self == NULL || object_name == NULL || session == NULL || method_name == NULL || args == NULL) {
        ERROR("orange_lua_worker_create_task: Param is null!\n");
        return -1;
    }

    struct orange_lua_worker * worker = *self;

    if (worker == NULL) {
        ERROR("orange_lua_worker_create_task: Worker is null!\n");
        return -1;
    }

    struct orange_lua_task * task = calloc(1, sizeof(struct orange_lua_task));
    if (task == NULL) {
        ERROR("orange_lua_worker_create_task: Failed to allocate task!\n");
        return -1;
    }

    memcpy(&task->session, session, sizeof(struct orange_session));

    task->object_name = strdup(object_name);
    task->method_name = strdup(method_name);

    if (task->object_name == NULL || task->method_name == NULL) {
        ERROR("orange_lua_worker_create_task: Failed to strdup method or object name!\n");

        if (task != NULL) {
            free(task);
        }

        response->status = JSONRPC_RESPONSE_STATUS_ERROR;

        if (orange_jsonrpc_response_delete(&response) != 0) {
            ERROR("orange_lua_worker_create_task: Failed to delete JSON-RPC response!\n");
        }

        if (orange_message_delete(&call_message) != 0) {
            ERROR("orange_lua_worker_create_task: Failed to delete calling message!\n");
        }

        return -1;
    }

    task->call_message = call_message;
    task->args = args;
    task->jsonrpc_response = response;

    pthread_mutex_lock(&worker->queue_lock);

    list_add_tail(&task->list, &worker->pending_task_queue);
    worker->pending_tasks++;
    pthread_cond_signal(&worker->task_ready);

    pthread_mutex_unlock(&worker->queue_lock);

    return 0;
}