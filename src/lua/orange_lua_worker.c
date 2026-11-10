//
// Created by Riley J. Theriault (she/her) on 10/25/26.
// Email: rileyjtheriault@gmail.com
//

#include "orange_lua_worker.h"

#include <dirent.h>
#include <unistd.h>
#include <utype/list.h>

#include "../rpc/json_rpc.h"
#include "../rpc/orange_server.h"
#include "../utils/string.h"

static int _orange_lua_worker_delete_task(struct orange_lua_task ** self) {
    if (self == NULL || *self == NULL) {
        ERROR("_orange_lua_worker_delete_task: Param is null!\n");
        return -1;
    }
    
    struct orange_lua_task * task = *self;

    if (orange_jsonrpc_response_delete(&task->jsonrpc_response) != 0) {
        ERROR("_orange_lua_worker_thread: Failed to delete sent JSON-RPC response!\n");
    }

    if (orange_message_delete(&task->call_message) != 0) {
        ERROR("_orange_lua_worker_thread: Failed to delete call message!\n");
    }

    if (task->method_name != NULL) {
        free(task->method_name);
    }

    if (task->object_name != NULL) {
        free(task->object_name);
    }

    if (task != NULL) {
        free(task);
    }

    *self = NULL;

    return 0;
}

static void * _orange_lua_worker_thread(void * _self) {
    struct orange_lua_worker * self = (struct orange_lua_worker *)(_self);

    while (!self->shutdown) {
        pthread_mutex_lock(&self->queue_lock);

        size_t processed_tasks = 0;

        while (!list_empty(&self->pending_task_queue)) {
            struct orange_lua_task * task = list_first_entry(&self->pending_task_queue, struct orange_lua_task, list);
            list_del_init(&task->list);
            self->pending_tasks--;


            if (task == NULL) {
                ERROR("_orange_lua_worker_thread: Null task in queue!\n");

                pthread_mutex_unlock(&self->queue_lock);

                pthread_exit(NULL);
                return NULL;
            }

            pthread_mutex_unlock(&self->queue_lock);

            TRACE("_orange_lua_worker_thread: Processing task for %s method from %s object. Pending tasks: %zu\n",
                  task->method_name, task->object_name, self->pending_tasks);

#if !(ORANGE_LUA_LOAD_OBJECTS_ON_DEMAND)
            struct orange_string object_name = { .ptr = task->object_name, .len = strlen(task->object_name) };

            size_t out_idx = 0;
            if (orange_hashmap_find(self->plugins, &object_name, &out_idx) == 0) {
                struct orange_luaobject * plugin = ORANGE_HASHMAP_GET_INDEX_VALUE(self->plugins, out_idx, struct orange_luaobject);

                if (plugin != NULL) {
                    orange_luaobject_call(plugin, &task->session, task->method_name, task->args, &task->jsonrpc_response->message->buf);
                }
            } else {
                orange_blob_add_jsonrpc_error(&task->jsonrpc_response->message->buf, JSONRPC_ERROR_METHOD_NOT_FOUND);
            }
#else
            char plugin_path[PATH_MAX];
            const int snprintf_ret = snprintf(plugin_path, sizeof(plugin_path), "%s/%s.lua", self->plugin_path, task->object_name);

            if (snprintf_ret < 0 || snprintf_ret >= sizeof(plugin_path)) {
                ERROR("_orange_lua_worker_thread: Plugin path too long!\n");
                orange_blob_add_jsonrpc_error(&task->jsonrpc_response->message->buf, JSONRPC_ERROR_INTERNAL_ERROR);
            } else {
                struct orange_luaobject plugin = { 0 };

                if (orange_luaobject_new(&plugin, task->object_name) == 0) {
                    if (orange_luaobject_load(&plugin, plugin_path, NULL) == 0) {
                        orange_luaobject_call(&plugin, &task->session, task->method_name, task->args, &task->jsonrpc_response->message->buf);
                    } else {
                        orange_blob_add_jsonrpc_error(&task->jsonrpc_response->message->buf, JSONRPC_ERROR_METHOD_NOT_FOUND);
                    }

                    if (orange_luaobject_delete(&plugin) != 0) {
                        ERROR("_orange_lua_worker: Failed to free on-demand loaded plugin: %s!\n", task->object_name);
                    }
                } else {
                    ERROR("_orange_lua_worker: Failed to create new luaobject for plugin: %s!\n", task->object_name);

                    orange_blob_add_jsonrpc_error(&task->jsonrpc_response->message->buf, JSONRPC_ERROR_INTERNAL_ERROR);
                }
            }
#endif

            if (orange_jsonrpc_response_complete(task->jsonrpc_response) != 0) {
                ERROR("_orange_lua_worker_thread: Failed to complete new JSON-RPC response!\n");

                task->jsonrpc_response->status = JSONRPC_RESPONSE_STATUS_ERROR;

                if (_orange_lua_worker_delete_task(&task) != 0) {
                    ERROR("_orange_lua_worker_thread: Failed to delete task!\n");
                }

                pthread_mutex_lock(&self->queue_lock);

                continue;
            }

            if (orange_debug_level >= JUCI_DBG_TRACE) {
                TRACE("_orange_lua_worker_thread: Sending back: ");
                orange_blob_field_dump_json(orange_blob_field_first_child(orange_blob_head(&task->jsonrpc_response->message->buf)));
            }

            orange_server_send(self->websocket_server, &task->jsonrpc_response->message);

            if (_orange_lua_worker_delete_task(&task) != 0) {
                ERROR("_orange_lua_worker_thread: Failed to delete task!\n");
            }

            processed_tasks++;

            pthread_mutex_lock(&self->queue_lock);
        }

        if (processed_tasks == 0) {
            pthread_cond_wait(&self->task_ready, &self->queue_lock);
        }

        pthread_mutex_unlock(&self->queue_lock);
    }

    pthread_exit(NULL);
    return NULL;
}

static int _orange_load_plugins(struct orange_lua_worker * self, const char * path, const char * base_path) {
    int ret = 0;

    if (base_path == NULL) {
        base_path = path;
    }

    DIR * dir = opendir(path);
    if (dir == NULL) {
        ERROR("_orange_load_plugins: Could not open directory %s\n", path);
        return -ENOENT;
    }

    const orange_blob_offset_t signature_table = orange_blob_open_table(&self->plugin_signatures);

    const size_t path_length = strlen(path);
    const size_t base_path_length = strlen(base_path);

    const bool base_path_has_trailing_slash = base_path[base_path_length - 1] == '/';

    struct dirent * ent = 0;
    while ((ent = readdir(dir))) {
        if (strcmp(ent->d_name, ".") == 0 || strcmp(ent->d_name, "..") == 0) {
            continue;
        }

        char filename[PATH_MAX];

        if (path[path_length - 1] == '/') {
            snprintf(filename, sizeof(filename), "%s%s", path, ent->d_name);
        } else {
            snprintf(filename, sizeof(filename), "%s/%s", path, ent->d_name);
        }

        if (ent->d_type == DT_DIR) {
            ret |= _orange_load_plugins(self, filename, base_path);
        } else if(ent->d_type == DT_REG || ent->d_type == DT_LNK){
            const char * extension = strrchr(filename, '.');
            if (extension == NULL) {
                continue;
            }

            if (strcmp(extension, ".lua") != 0) {
                continue;
            }

            const char * name = filename + base_path_length;
            if (base_path_has_trailing_slash) {
                name--;
            }

            struct orange_string * object_name = NULL;
            if (orange_string_new(&object_name, name) != 0) {
                ERROR("_orange_load_plugins: Failed to create new string for object name!\n");
                continue;
            }
            object_name->ptr[object_name->len - 4] = '\0';
            object_name->len -= 4;

#if !(ORANGE_LUA_LOAD_OBJECTS_ON_DEMAND)
            size_t plugin_idx = 0;
            if (orange_hashmap_emplace(self->plugins, object_name, NULL, &plugin_idx) != 0) {
                ERROR("_orange_load_plugins: Trying to load plugin for object that already exists in the directory!\n");
                orange_string_delete(&object_name);
                continue;
            }

            struct orange_luaobject * plugin = ORANGE_HASHMAP_GET_INDEX_VALUE(self->plugins, plugin_idx, struct orange_luaobject);
            if (orange_luaobject_new(plugin, object_name->ptr) != 0) {
                ERROR("_orange_load_plugins: Failed to create new luaobject for plugin: %s!\n", filename);

                if (orange_hashmap_remove(self->plugins, object_name) != 0) {
                    ERROR("_orange_load_plugins: Failed to remove plugin that failed to load from map!\n");
                }

                orange_string_delete(&object_name);
                continue;
            }

            if (orange_luaobject_load(plugin, filename, &self->plugin_signatures) != 0) {
                ERROR("_orange_load_plugins: Could not load plugin %s\n", filename);

                if (orange_luaobject_delete(plugin) != 0) {
                    ERROR("_orange_load_plugins: Failed to free state for that failed to load!\n");
                }

                if (orange_hashmap_remove(self->plugins, object_name) != 0) {
                    ERROR("_orange_load_plugins: Failed to remove plugin that failed to load from map!\n");
                }

                orange_string_delete(&object_name);
                continue;
            }

            if (orange_string_free_wrapper(&object_name) != 0) {
                ERROR("_orange_load_plugins: Failed to free temporary object name string wrapper!\n");
            }
#else
            struct orange_luaobject plugin = { 0 };
            if (orange_luaobject_new(&plugin, object_name->ptr) != 0) {
                ERROR("_orange_load_plugins: Failed to create new luaobject for plugin: %s!\n", filename);

                orange_string_delete(&object_name);
                continue;
            }

            if (orange_luaobject_load(&plugin, filename, &self->plugin_signatures) != 0) {
                ERROR("_orange_load_plugins: Could not load plugin %s\n", filename);

                if (orange_luaobject_delete(&plugin) != 0) {
                    ERROR("_orange_load_plugins: Failed to free state for that failed to load!\n");
                }

                orange_string_delete(&object_name);
                continue;
            }

            if (orange_luaobject_delete(&plugin) != 0) {
                ERROR("_orange_load_plugins: Failed to free temporarily loaded plugin!\n");
            }

            if (orange_string_delete(&object_name) != 0) {
                ERROR("_orange_load_plugins: Failed to delete object name string!\n");
            }
#endif
        }
    }

    orange_blob_close_table(&self->plugin_signatures, signature_table);

    closedir(dir);
    return ret;
}

static bool _orange_compare_plugin_name(const void * left, const void * right) {
    const struct orange_string * left_str = (const struct orange_string *)(left);
    const struct orange_string * right_str = (const struct orange_string *)(right);

    return strcmp(left_str->ptr, right_str->ptr) == 0;
}

static uint64_t _orange_hash_plugin_name(const void * key) {
    const struct orange_string * key_str = (struct orange_string *)(key);
    return noncryptographic_hash(key_str->ptr, key_str->len);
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
    worker->timeout = 500000;

    worker->plugin_path = strdup(plugin_path);
    if (worker->plugin_path == NULL) {
        ERROR("orange_lua_worker_init: Failed to strdup lua plugin path!\n");

        free(worker);

        return -1;
    }

#if !(ORANGE_LUA_LOAD_OBJECTS_ON_DEMAND)
    if (orange_hashmap_new(&worker->plugins, sizeof(struct orange_string), sizeof(struct orange_luaobject),
                           _orange_compare_plugin_name, _orange_hash_plugin_name) != 0) {
        ERROR("orange_lua_worker_init: Failed to create new hashmap for plugins!\n");

        free(worker->plugin_path);
        free(worker);

        return -1;
    }
#endif

    if (orange_blob_init(&worker->plugin_signatures, NULL, 0) != 0) {
        ERROR("_orange_load_plugins: Failed to create blob for plugin signatures!\n");
        return -1;
    }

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

    orange_blob_free(&worker->plugin_signatures);

#if !(ORANGE_LUA_LOAD_OBJECTS_ON_DEMAND)
    ORANGE_HASHMAP_FOR_EACH_NOT_EMPTY(worker->plugins) {
        struct orange_string * key = ORANGE_HASHMAP_GET_INDEX_KEY(worker->plugins, i, struct orange_string);
        struct orange_luaobject * value = ORANGE_HASHMAP_GET_INDEX_VALUE(worker->plugins, i, struct orange_luaobject);

        if (key->ptr != NULL) {
            free(key->ptr);
            key->ptr = NULL;
        }

        if (orange_luaobject_delete(value) != 0) {
            ERROR("orange_lua_worker_delete: Failed to delete plugin!\n");
        }
    }

    if (orange_hashmap_delete(&worker->plugins) != 0) {
        ERROR("orange_lua_worker_delete: Failed to delete plugin hashmap!\n");
    }
#endif

    list_del_init(&worker->pending_task_queue);

    free(worker->plugin_path);
    free(worker);

    *self = NULL;

    return 0;
}

int orange_lua_worker_create_task(struct orange_lua_worker ** self, const struct orange_session * session, const char * object_name, const char * method_name,
    struct orange_message * call_message, const struct orange_blob_field * args, struct orange_jsonrpc_response * response) {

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

        if (task->object_name != NULL) {
            free(task->object_name);
        }

        if (task->method_name != NULL) {
            free(task->method_name);
        }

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
