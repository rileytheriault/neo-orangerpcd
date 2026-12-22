//
// Created by Riley J. Theriault (she/her) on 10/25/26.
// Email: rileyjtheriault@gmail.com
//

#include "orange_rpc_worker.h"

#include <errno.h>
// ReSharper disable once CppUnusedIncludeDirective
#include <limits.h>
#include <dirent.h>
#include <sys/prctl.h>
#include <sys/stat.h>

#include "utils/string.h"
#include "internal.h"
#include "utils/utype/list.h"

#include "rpc/json_rpc.h"
#include "rpc/impl/orange_rpc_impl.h"

#ifdef ORANGE_WITH_LUA
#include "lua/orange_luaobject.h"
#endif
#include <unistd.h>

#include "websocket/orange_server.h"
#include "blobpack/orange_blob_json_enc.h"
#ifdef ORANGE_WITH_UCODE
#include "ucode/orange_ucobject.h"
#endif

static int _orange_rpc_worker_delete_task(struct orange_rpc_task ** self) {
    struct orange_rpc_task * task = *self;

    if (!task->internal) {
        pthread_mutex_unlock(&task->session->user->active_session_lock);
        orange_jsonrpc_response_delete(&task->jsonrpc_response);
        orange_blob_free(&task->args_blob);
        free(task->method_name);
        free(task->object_name);
        free(task);
        *self = NULL;
    } else {
        orange_blob_free(&task->args_blob);
        orange_blob_free(&task->jsonrpc_response->message.buf);
    }

    return 0;
}

static int _orange_rpc_rebuild_response(struct orange_rpc_task * task, struct orange_message ** response_message) {
    task->jsonrpc_response->status = JSONRPC_RESPONSE_STATUS_ERROR;
    if (!task->internal) {
        const uint64_t peer = task->jsonrpc_response->message.peer;
        const uint32_t res_id = task->jsonrpc_response->id;
        orange_jsonrpc_response_delete(&task->jsonrpc_response);
        if (orange_jsonrpc_response_new(&task->jsonrpc_response) != 0) {
            goto error;
        }
        if (orange_jsonrpc_response_initialize(task->jsonrpc_response, peer) != 0) {
            goto error;
        }
        if (orange_jsonrpc_response_enumerate(task->jsonrpc_response, res_id) != 0) {
            goto error;
        }
        *response_message = &task->jsonrpc_response->message;
        orange_blob_add_jsonrpc_error(&(*response_message)->buf, JSONRPC_ERROR_INTERNAL_ERROR);
        return 0;
    }

    orange_blob_free(&task->jsonrpc_response->message.buf);
    if (orange_blob_init(&task->jsonrpc_response->message.buf, 0) != 0) {
        goto error;
    }
    task->jsonrpc_response->response_table = orange_blob_open_table(&task->jsonrpc_response->message.buf);
    *response_message = &task->jsonrpc_response->message;
    orange_blob_add_jsonrpc_error(&(*response_message)->buf, JSONRPC_ERROR_INTERNAL_ERROR);
    return 0;
error:
    _orange_rpc_worker_delete_task(&task);
    return -1;
}

struct orange_jsonrpc_response * orange_rpc_worker_process_task(const struct orange_rpc_worker * self, struct orange_rpc_task * task) {
    TRACE("Processing task for %s method from %s object. Pending tasks: %zu\n",
          task->method_name, task->object_name, self->pending_tasks);

    struct orange_message * response_message = &task->jsonrpc_response->message;

    const size_t object_name_len = strlen(task->object_name);

    struct orange_rpc_id c_impl_id = { 0 };
    c_impl_id.object_name.ptr = task->object_name;
    c_impl_id.object_name.len = object_name_len;
    c_impl_id.method_name.ptr = task->method_name;
    c_impl_id.method_name.len = strlen(task->method_name);

    size_t c_impl_idx = 0;
    if (orange_hashmap_find(&self->c_impl_map, &c_impl_id, &c_impl_idx) == 0) {
        const struct orange_rpc_id * id = orange_hashmap_get_index_key(&self->c_impl_map, c_impl_idx, struct orange_rpc_id);
        const struct orange_rpc_impl * c_impl = orange_hashmap_get_index_value(&self->c_impl_map, c_impl_idx, struct orange_rpc_impl);
        if (c_impl->call(id, self->ctx, task->session, task->args, &response_message->buf) < 0) {
            if (_orange_rpc_rebuild_response(task, &response_message) != 0) {
                return NULL;
            }
        }

        goto finish;
    }

    const struct orange_string object_name = { .ptr = task->object_name, .len = object_name_len };
    size_t plugin_idx = 0;

#ifdef ORANGE_WITH_LUA
#if !(ORANGE_LUA_LOAD_OBJECTS_ON_DEMAND)
    if (orange_hashmap_find(&self->lua_plugins, &object_name, &plugin_idx) == 0) {
        struct orange_luaobject * plugin = orange_hashmap_get_index_value(&self->lua_plugins, plugin_idx, struct orange_luaobject);
        if (orange_luaobject_call(plugin, task->session, task->method_name, task->args, &response_message->buf) != 0) {
            goto not_found;
        }
        goto finish;
    }
#else
    char plugin_path[PATH_MAX];
    const int snprintf_ret = snprintf(plugin_path, sizeof(plugin_path), "%s/%s.lua", self->plugin_path, task->object_name);

    if (snprintf_ret < 0 || snprintf_ret >= sizeof(plugin_path)) {
        ERROR("Plugin path too long!\n");
        orange_blob_add_jsonrpc_error(&response_message->buf, JSONRPC_ERROR_INTERNAL_ERROR);
    } else {
        struct orange_luaobject plugin = { 0 };

        if (orange_luaobject_new(&plugin, task->object_name) == 0) {
            if (orange_luaobject_load(&plugin, plugin_path, NULL) == 0) {
                if (orange_luaobject_call(&plugin, task->session, task->method_name, task->args, &response_message->buf) != 0) {
                    orange_luaobject_delete(&plugin)
                    goto not_found;
                }
                orange_luaobject_delete(&plugin);
                goto finish;
            }
            orange_luaobject_delete(&plugin);
            goto not_found;
        } else {
            ERROR("Failed to create new luaobject for plugin: %s!\n", task->object_name);
            orange_blob_add_jsonrpc_error(&response_message->buf, JSONRPC_ERROR_INTERNAL_ERROR);
        }
    }
#endif
#endif
not_found:
#ifdef ORANGE_WITH_UCODE
    if (orange_hashmap_find(&self->ucode_plugins, &object_name, &plugin_idx) == 0) {
        struct orange_ucobject * plugin = orange_hashmap_get_index_value(&self->ucode_plugins, plugin_idx, struct orange_ucobject);
        if (orange_ucobject_call(plugin, task->session, task->method_name, task->args, &response_message->buf) < 0) {
            if (_orange_rpc_rebuild_response(task, &response_message) != 0) {
                return NULL;
            }
        }
        goto finish;
    }
#endif
    orange_blob_add_jsonrpc_error(&response_message->buf, JSONRPC_ERROR_METHOD_NOT_FOUND);
finish:
    return task->jsonrpc_response;
}

static void * _orange_rpc_thread(void * _thread) {
    struct orange_rpc_thread * thread = (struct orange_rpc_thread *)(_thread);

    char thread_name[32];
    snprintf(thread_name, sizeof(thread_name), "rpc_worker_%u", thread->tid);
    prctl(PR_SET_NAME, thread_name);

    struct orange_rpc_worker * self = thread->worker;

    pthread_mutex_lock(&self->lock);
    while (!self->shutdown) {
        while (!list_empty(&self->task_queue)) {
            struct orange_rpc_task * task = list_first_entry(&self->task_queue, struct orange_rpc_task, list);
            list_del_init(&task->list);
            self->pending_tasks--;

            pthread_mutex_unlock(&self->lock);
            const struct orange_jsonrpc_response * response = orange_rpc_worker_process_task(self, task);
            if (response != NULL) {
                if (orange_jsonrpc_response_complete(task->jsonrpc_response) != 0) {
                    ERROR("Failed to complete JSON-RPC response!\n");
                    task->jsonrpc_response->status = JSONRPC_RESPONSE_STATUS_ERROR;
                    _orange_rpc_worker_delete_task(&task);
                    pthread_mutex_lock(&self->lock);
                    continue;
                }

                if (orange_debug_level >= ORANGE_DBG_TRACE) {
                    char * json = NULL;
                    size_t json_length = 0;
                    if (orange_blob_field_to_json(orange_blob_field_first_child(
                        orange_blob_head(&task->jsonrpc_response->message.buf)),
                        &json, &json_length) == 0) {
                        TRACE("Sending back: %s\n", json);
                        free(json);
                    }
                }

                orange_server_send(self->websocket_server, response);
                _orange_rpc_worker_delete_task(&task);
            }
            pthread_mutex_lock(&self->lock);
        }

        pthread_cond_wait(&self->task_ready, &self->lock);
    }
    pthread_cond_signal(&thread->thread_shutdown);
    pthread_mutex_unlock(&self->lock);

    pthread_exit(NULL);
    return NULL;
}

enum orange_plugin_type {
    LUA_PLUGIN = 0,
    UCODE_PLUGIN = 1
};

static int _orange_load_plugins(struct orange_rpc_worker * self, const char * path, const char * base_path) {
    int ret = 0;

    if (base_path == NULL) {
        base_path = path;
    }

    DIR * dir = opendir(path);
    if (dir == NULL) {
        ERROR("Could not open directory %s\n", path);
        return -1;
    }

    const size_t path_length = strlen(path);
    const size_t base_path_length = strlen(base_path);

    const bool base_path_has_trailing_slash = base_path[base_path_length - 1] == '/';

    struct dirent * ent = NULL;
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
            struct stat st = { 0 };
            if (stat(filename, &st) != 0) {
                ERROR("Failed to get permissions for plugin directory: %s!\n", filename);
                continue;
            }
            if ((st.st_mode & 0777) != 0700) {
                ERROR("Plugin directory %s must have 0700 permissions! Not loading!\n", filename);
                continue;
            }

            ret |= _orange_load_plugins(self, filename, base_path);
        } else if (ent->d_type == DT_REG || ent->d_type == DT_LNK) {
            struct stat st = { 0 };
            if (stat(filename, &st) != 0) {
                ERROR("Failed to get permissions for plugin: %s!\n", filename);
                continue;
            }
            if ((st.st_mode & 0777) != 0700) {
                ERROR("Plugin %s must have 0700 permissions! Not loading!\n", filename);
                continue;
            }

            const char * extension = strrchr(filename, '.');
            if (extension == NULL) {
                continue;
            }

            enum orange_plugin_type type;
#ifdef ORANGE_WITH_LUA
            if (strcmp(extension, ".lua") == 0) {
                type = LUA_PLUGIN;
            } else {
#endif
#ifdef ORANGE_WITH_UCODE
                if (strcmp(extension, ".uc") == 0) {
                    type = UCODE_PLUGIN;
                } else {
#endif
                    continue;
#ifdef ORANGE_WITH_UCODE
                }
#endif
#ifdef ORANGE_WITH_LUA
            }
#endif

            const char * name = filename + base_path_length;
            if (base_path_has_trailing_slash) {
                name--;
            }

            struct orange_string * object_name = NULL;
            if (orange_string_new(&object_name, name) != 0) {
                ERROR("Failed to create new string for object name!\n");
                continue;
            }

            size_t plugin_idx = 0;

#ifdef ORANGE_WITH_LUA
            if (type == LUA_PLUGIN) {
                object_name->ptr[object_name->len - 4] = '\0';
                object_name->len -= 4;

                TRACE("Loading lua plugin: %s\n", object_name->ptr);

#if !(ORANGE_LUA_LOAD_OBJECTS_ON_DEMAND)
                if (orange_hashmap_emplace(&self->lua_plugins, object_name, NULL, &plugin_idx) != 0) {
                    ERROR("Duplicate object names in map!\n");
                    orange_string_delete(&object_name);
                    continue;
                }

                struct orange_luaobject * plugin = orange_hashmap_get_index_value(&self->lua_plugins, plugin_idx, struct orange_luaobject);
                if (orange_luaobject_new(plugin, object_name->ptr) != 0) {
                    ERROR("Failed to create new luaobject for plugin: %s!\n", filename);
                    orange_hashmap_remove(&self->lua_plugins, object_name);
                    orange_string_delete(&object_name);
                    continue;
                }

                if (orange_luaobject_load(plugin, filename, &self->plugin_signatures) != 0) {
                    ERROR("Could not load plugin %s\n", filename);
                    orange_luaobject_delete(plugin);
                    orange_hashmap_remove(&self->lua_plugins, object_name);
                    orange_string_delete(&object_name);
                    continue;
                }

                if (orange_string_free_wrapper(&object_name) != 0) {
                    ERROR("Failed to free temporary object name string wrapper!\n");
                }
    #else
                struct orange_luaobject plugin = { 0 };
                if (orange_luaobject_new(&plugin, object_name->ptr) != 0) {
                    ERROR("Failed to create new luaobject for plugin: %s!\n", filename);

                    orange_string_delete(&object_name);
                    continue;
                }

                if (orange_luaobject_load(&plugin, filename, &self->plugin_signatures) != 0) {
                    ERROR("Could not load plugin %s\n", filename);

                    if (orange_luaobject_delete(&plugin) != 0) {
                        ERROR("Failed to free state for that failed to load!\n");
                    }

                    orange_string_delete(&object_name);
                    continue;
                }

                if (orange_luaobject_delete(&plugin) != 0) {
                    ERROR("Failed to free temporarily loaded plugin!\n");
                }

                if (orange_string_delete(&object_name) != 0) {
                    ERROR("Failed to delete object name string!\n");
                }
#endif
            } else {
#endif
#ifdef ORANGE_WITH_UCODE
                object_name->ptr[object_name->len - 3] = '\0';
                object_name->len -= 3;

                TRACE("Loading ucode plugin: %s\n", object_name->ptr);

                if (orange_hashmap_emplace(&self->ucode_plugins, object_name, NULL, &plugin_idx) != 0) {
                    ERROR("Duplicate object names in map!\n");
                    orange_string_delete(&object_name);
                    continue;
                }

                struct orange_ucobject * plugin = orange_hashmap_get_index_value(&self->ucode_plugins, plugin_idx, struct orange_ucobject);
                if (orange_ucobject_init(plugin, object_name->ptr) != 0) {
                    ERROR("Failed to create new luaobject for plugin: %s!\n", filename);
                    orange_hashmap_remove(&self->ucode_plugins, object_name);
                    orange_string_delete(&object_name);
                    continue;
                }

                if (orange_ucobject_load(plugin, filename, &self->plugin_signatures) != 0) {
                    ERROR("Could not load plugin %s\n", filename);
                    orange_ucobject_free(plugin);
                    orange_hashmap_remove(&self->ucode_plugins, object_name);
                    continue;
                }

                if (orange_string_free_wrapper(&object_name) != 0) {
                    ERROR("Failed to free temporary object name string wrapper!\n");
                }
#endif
#ifdef ORANGE_WITH_LUA
            }
#endif
        }
    }

    closedir(dir);
    return ret;
}

static bool _orange_compare_plugin_name(const void * left, const void * right) {
    const struct orange_string * left_str = (const struct orange_string *)(left);
    const struct orange_string * right_str = (const struct orange_string *)(right);

    if (left_str->len != right_str->len) {
        return false;
    }

    return strcmp(left_str->ptr, right_str->ptr) == 0;
}

static uint64_t _orange_hash_plugin_name(const void * key) {
    const struct orange_string * key_str = (const struct orange_string *)(key);
    return noncryptographic_hash(key_str->ptr, key_str->len);
}

static bool _orange_compare_rpc_id(const void * left, const void * right) {
    const struct orange_rpc_id * left_id = (const struct orange_rpc_id *)(left);
    const struct orange_rpc_id * right_id = (const struct orange_rpc_id *)(right);

    if (left_id->object_name.len != right_id->object_name.len ||
        left_id->method_name.len != right_id->method_name.len) {
        return false;
    }

    return strcmp(left_id->object_name.ptr, right_id->object_name.ptr) == 0 &&
        strcmp(left_id->method_name.ptr, right_id->method_name.ptr) == 0;
}

static uint64_t _orange_hash_rpc_id(const void * key) {
    const struct orange_rpc_id * key_id = (const struct orange_rpc_id *)(key);
    uint64_t hash = noncryptographic_hash(key_id->object_name.ptr, key_id->object_name.len);
    hash ^= noncryptographic_hash(key_id->method_name.ptr, key_id->method_name.len);
    hash *= 0x9e3779b97f4a7c15ull;
    hash ^= (hash << 33) | (hash >> 31);
    hash *= 0xff51afd7ed558ccdull;
    hash ^= (hash << 29) | (hash >> 35);
    hash *= 0xc949d7c7509e6557ull;
    hash ^= (hash << 33) | (hash >> 31);
    return hash;
}

struct __attribute__((aligned(8))) _orange_blob_offset {
    orange_blob_offset_t offset;
};

int orange_rpc_worker_new(struct orange_rpc_worker ** out, const orange_server_t websocket_server, struct orange * ctx, const char * plugin_path) {
    struct orange_rpc_worker * worker = calloc(1, sizeof(struct orange_rpc_worker));
    if (worker == NULL) {
        ERROR("Failed to allocate memory for RPC worker state!\n");
        return -1;
    }

    if (pthread_mutex_init(&worker->lock, NULL) != 0) {
        ERROR("Failed to initialize pthread mutex!\n");
        free(worker);
        return -1;
    }

    if (pthread_cond_init(&worker->task_ready, NULL) != 0) {
        ERROR("Failed to initialize pthread cond!\n");
        free(worker);
        return -1;
    }

    INIT_LIST_HEAD(&worker->task_queue);
    INIT_LIST_HEAD(&worker->threads);

    worker->ctx = ctx;
    worker->websocket_server = websocket_server;
    worker->shutdown = false;

    worker->plugin_path = strdup(plugin_path);
    if (worker->plugin_path == NULL) {
        ERROR("Failed to strdup lua plugin path!\n");

        pthread_mutex_destroy(&worker->lock);
        pthread_cond_destroy(&worker->task_ready);

        free(worker);

        return -1;
    }

    if (orange_hashmap_init(&worker->c_impl_map, sizeof(struct orange_rpc_id), sizeof(struct orange_rpc_impl),
        _orange_compare_rpc_id, _orange_hash_rpc_id) != 0) {
        ERROR("Failed to create new hashmap for c implementations!\n");

        free(worker->plugin_path);

        pthread_mutex_destroy(&worker->lock);
        pthread_cond_destroy(&worker->task_ready);

        free(worker);

        return -1;
    }

    if (orange_blob_init(&worker->plugin_signatures,  0) != 0) {
        ERROR("Failed to create blob for plugin signatures!\n");

        orange_hashmap_free(&worker->c_impl_map);

        free(worker->plugin_path);

        pthread_mutex_destroy(&worker->lock);
        pthread_cond_destroy(&worker->task_ready);

        free(worker);

        return -1;
    }

#ifdef ORANGE_WITH_LUA
#if !(ORANGE_LUA_LOAD_OBJECTS_ON_DEMAND)
    if (orange_hashmap_init(&worker->lua_plugins, sizeof(struct orange_string), sizeof(struct orange_luaobject),
        _orange_compare_plugin_name, _orange_hash_plugin_name) != 0) {
        ERROR("Failed to create new hashmap for lua plugins!\n");

        orange_blob_free(&worker->plugin_signatures);
        orange_hashmap_free(&worker->c_impl_map);

        free(worker->plugin_path);

        pthread_mutex_destroy(&worker->lock);
        pthread_cond_destroy(&worker->task_ready);

        free(worker);

        return -1;
    }
#endif
#endif
#ifdef ORANGE_WITH_UCODE
    if (orange_hashmap_init(&worker->ucode_plugins, sizeof(struct orange_string), sizeof(struct orange_ucobject),
        _orange_compare_plugin_name, _orange_hash_plugin_name) != 0) {
        ERROR("Failed to create new hashmap for ucode plugins!\n");

#ifdef ORANGE_WITH_LUA
        orange_hashmap_free(&worker->lua_plugins);
#endif
        orange_blob_free(&worker->plugin_signatures);
        orange_hashmap_free(&worker->c_impl_map);

        free(worker->plugin_path);

        pthread_mutex_destroy(&worker->lock);
        pthread_cond_destroy(&worker->task_ready);

        free(worker);

        return -1;
    }
#endif

    if (orange_rpc_impl_publish_apis(&worker->c_impl_map) != 0) {
        ERROR("Failed to publish C api implementations!\n");
        goto error;
    }

    struct orange_hashmap c_obj_map = { 0 };
    if (orange_hashmap_init(&c_obj_map, sizeof(struct orange_string), sizeof(struct orange_blob) + sizeof(struct _orange_blob_offset),
        _orange_compare_plugin_name, _orange_hash_plugin_name) != 0) {
        ERROR("Failed to create new temporary hashmap!\n");
        goto error;
    }

    orange_hashmap_for_each_not_empty(&worker->c_impl_map) {
        const struct orange_rpc_id * id = orange_hashmap_get_index_key(&worker->c_impl_map, i, const struct orange_rpc_id);
        const struct orange_rpc_impl * impl = orange_hashmap_get_index_value(&worker->c_impl_map, i, const struct orange_rpc_impl);

        size_t object_idx = -1;
        bool exists = true;
        if (orange_hashmap_find(&c_obj_map, &id->object_name, &object_idx) != 0) {
            if (orange_hashmap_emplace(&c_obj_map, &id->object_name, NULL, &object_idx) != 0) {
                ERROR("Failed to emplace new object in map!\n");
                orange_hashmap_free(&c_obj_map);
                goto error;
            }
            exists = false;
        }

        struct orange_blob * blob = orange_hashmap_get_index_value(&c_obj_map, object_idx, struct orange_blob);

        if (!exists) {
            if (orange_blob_init(blob, 0) != 0) {
                ERROR("Failed to init blob!\n");
                orange_hashmap_free(&c_obj_map);
                goto error;
            }

            const orange_blob_offset_t table = orange_blob_open_table(blob);
            memcpy((uint8_t *)(blob) + sizeof(struct orange_blob) +
                __builtin_offsetof(struct _orange_blob_offset, offset), &table, sizeof(orange_blob_offset_t));
        }

        orange_blob_put_string(blob, id->method_name.ptr);
        const orange_blob_offset_t array = orange_blob_open_array(blob);
        orange_blob_close_array(blob, array);
    }

    const orange_blob_offset_t signature_table = orange_blob_open_table(&worker->plugin_signatures);

    orange_hashmap_for_each_not_empty(&c_obj_map) {
        const struct orange_string * obj_name = orange_hashmap_get_index_key(&c_obj_map, i, const struct orange_string);
        struct orange_blob * blob = orange_hashmap_get_index_value(&c_obj_map, i, struct orange_blob);
        orange_blob_offset_t table_offset;
        memcpy(&table_offset, (uint8_t *)(blob) + sizeof(struct orange_blob) +
            __builtin_offsetof(struct _orange_blob_offset, offset), sizeof(orange_blob_offset_t));
        orange_blob_close_table(blob, table_offset);

        orange_blob_put_string(&worker->plugin_signatures, obj_name->ptr);
        orange_blob_put_field(&worker->plugin_signatures, orange_blob_offset_to_field(blob, table_offset));

        orange_blob_free(blob);
    }

    orange_hashmap_free(&c_obj_map);

#if defined(ORANGE_WITH_LUA) || defined(ORANGE_WITH_UCODE)
    if (_orange_load_plugins(worker, worker->plugin_path, NULL) != 0) {
        ERROR("Failed to load plugins!\n");
        goto error;
    }
#endif

    orange_blob_close_table(&worker->plugin_signatures, signature_table);

    for (size_t i = 0; i < NUM_ORANGE_RPC_WORKER_THREADS; ++i) {
        struct orange_rpc_thread * thread = calloc(1, sizeof(struct orange_rpc_thread));
        thread->tid = i;
        thread->worker = worker;

        if (pthread_cond_init(&thread->thread_shutdown, NULL) != 0) {
            ERROR("Failed to initialize pthread cond!\n");
            goto error;
        }

        if (pthread_create(&thread->pthread, NULL, _orange_rpc_thread, thread) != 0) {
            ERROR("Failed to create worker thread #%zu!\n", i);
            goto error;
        }

        list_add_tail(&thread->list, &worker->threads);
    }

    *out = worker;

    return 0;

error:
    orange_rpc_worker_delete(&worker);
    return -1;
}

void orange_rpc_worker_delete(struct orange_rpc_worker ** self) {
    if (self == NULL || *self == NULL) {
        return;
    }

    struct orange_rpc_worker * worker = *self;

    pthread_mutex_lock(&worker->lock);
    worker->shutdown = true;
    pthread_cond_broadcast(&worker->task_ready);
    pthread_mutex_unlock(&worker->lock);

    struct orange_rpc_thread * thread = NULL;
    struct orange_rpc_thread * tmp_thread = NULL;

    list_for_each_entry_safe(thread, tmp_thread, &worker->threads, list) {
        if (pthread_join(thread->pthread, NULL) != 0) {
            ERROR("Failed to join worker thread #%u!\n", thread->tid);
        }
        free(thread);
    }

    pthread_mutex_destroy(&worker->lock);
    pthread_cond_destroy(&worker->task_ready);

    orange_blob_free(&worker->plugin_signatures);

    orange_hashmap_for_each_not_empty(&worker->c_impl_map) {
        struct orange_rpc_id * id = orange_hashmap_get_index_key(&worker->c_impl_map, i, struct orange_rpc_id);

        free(id->object_name.ptr);
        id->object_name.ptr = NULL;

        free(id->method_name.ptr);
        id->method_name.ptr = NULL;
    }

    orange_hashmap_free(&worker->c_impl_map);

#ifdef ORANGE_WITH_LUA
#if !(ORANGE_LUA_LOAD_OBJECTS_ON_DEMAND)
    orange_hashmap_for_each_not_empty(&worker->lua_plugins) {
        struct orange_string * key = orange_hashmap_get_index_key(&worker->lua_plugins, i, struct orange_string);
        struct orange_luaobject * value = orange_hashmap_get_index_value(&worker->lua_plugins, i, struct orange_luaobject);

        free(key->ptr);
        key->ptr = NULL;

        orange_luaobject_delete(value);
    }
    orange_hashmap_free(&worker->lua_plugins);
#endif
#endif
#ifdef ORANGE_WITH_UCODE
    orange_hashmap_for_each_not_empty(&worker->ucode_plugins) {
        struct orange_ucobject * plugin = orange_hashmap_get_index_value(&worker->ucode_plugins, i, struct orange_ucobject);
        orange_ucobject_free(plugin);
    }
    orange_hashmap_free(&worker->ucode_plugins);
#endif

    struct orange_rpc_task * task = NULL;
    struct orange_rpc_task * tmp_task = NULL;

    list_for_each_entry_safe(task, tmp_task, &worker->task_queue, list) {
        _orange_rpc_worker_delete_task(&task);
    }

    free(worker->plugin_path);
    free(worker);

    *self = NULL;
}

int orange_rpc_worker_create_task(struct orange_rpc_worker * worker, struct orange_session * session, const char * object_name, const char * method_name,
    struct orange_blob * args_blob, const struct orange_blob_field * args, struct orange_jsonrpc_response * response) {

    struct orange_rpc_task * task = calloc(1, sizeof(struct orange_rpc_task));
    if (task == NULL) {
        ERROR("Failed to allocate task!\n");
        orange_blob_free(args_blob);
        response->status = JSONRPC_RESPONSE_STATUS_ERROR;
        orange_jsonrpc_response_delete(&response);
        return -1;
    }

    task->session = session;
    task->object_name = strdup(object_name);
    task->method_name = strdup(method_name);

    if (task->object_name == NULL || task->method_name == NULL) {
        ERROR("Failed to strdup method or object name!\n");

        free(task->object_name);
        free(task->method_name);
        free(task);

        response->status = JSONRPC_RESPONSE_STATUS_ERROR;
        orange_jsonrpc_response_delete(&response);
        return -1;
    }

    memcpy(&task->args_blob, args_blob, sizeof(struct orange_blob));
    task->args = args;
    task->jsonrpc_response = response;
    task->internal = false;

    pthread_mutex_lock(&worker->lock);

    list_add_tail(&task->list, &worker->task_queue);
    worker->pending_tasks++;
    pthread_cond_signal(&worker->task_ready);

    pthread_mutex_unlock(&worker->lock);

    return 0;
}

static bool _match_pattern(const char * str, const char * pat) {
    const char * s = str;
    const char * p = pat;
    const char * star_s = NULL;
    const char * star_p = NULL;
    while (*s != '\0') {
        if (*p == *s) {
            s++;
            p++;
        } else if (*p == '*') {
            star_p = p++;
            star_s = s;
        } else if (star_p != NULL) {
            p = star_p + 1;
            s = ++star_s;
        } else {
            return false;
        }
    }
    for (; *p == '*'; ++p) {

    }
    return *p == '\0';
}

void orange_rpc_methods_to_blob(const struct orange_rpc_worker * self, struct orange_session * session,
                                const char * filter, struct orange_blob * blob) {
    const bool pattern = filter != NULL && strcmp(filter, "*") != 0;

    const struct orange_blob_field * signatures = orange_blob_field_first_child(orange_blob_head(&self->plugin_signatures));

    const struct orange_blob_field * object_name = NULL;
    const struct orange_blob_field * object = NULL;
    orange_blob_field_for_each_kv(signatures, object_name, object) {
        const char * object_name_str = orange_blob_field_get_string(object_name);

        bool access = false;
        if (orange_session_access(session, "rpc", object_name_str,
            "*", "x", &access) != 0 || !access) {
            continue;
        }

        if (pattern && !_match_pattern(object_name_str, filter)) {
            continue;
        }

        orange_blob_put_field(blob, object_name);
        const orange_blob_offset_t obj_table = orange_blob_open_table(blob);

        if (orange_blob_field_type(object) == ORANGE_BLOB_FIELD_TABLE) {
            const struct orange_blob_field * method_name = NULL;
            const struct orange_blob_field * method_signature = NULL;
            orange_blob_field_for_each_kv(object, method_name, method_signature) {
                const char * method_name_str = orange_blob_field_get_string(method_name);
                if (orange_session_access(session, "rpc", object_name_str, method_name_str, "x", &access) != 0 || !access) {
                    continue;
                }

                orange_blob_put_field(blob, method_name);
                orange_blob_put_field(blob, method_signature);
            }
        }

        orange_blob_close_table(blob, obj_table);
    }
}
