//
// Created by Riley J. Theriault (she/her) on 10/25/26.
// Email: rileyjtheriault@gmail.com
//

#include "rpc/orange_rpc_worker.h"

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
        orange_session_dec_refs(task->session);
        orange_jsonrpc_response_delete(&task->response);
        orange_blob_free(&task->args_blob);
        free(task);
        *self = NULL;
    } else {
        orange_blob_free(&task->args_blob);
        orange_blob_free(&task->response->message.buf);
    }

    return 0;
}

static int _orange_rpc_rebuild_response(struct orange_rpc_task * task, struct orange_message ** response_message) {
    task->response->status = JSONRPC_RESPONSE_STATUS_ERROR;
    if (!task->internal) {
        const uint64_t peer = task->response->message.peer;
        const uint32_t res_id = task->response->id;
        orange_jsonrpc_response_delete(&task->response);
        if (orange_jsonrpc_response_new(&task->response) != 0) {
            goto error;
        }
        if (orange_jsonrpc_response_initialize(task->response, peer) != 0) {
            goto error;
        }
        if (orange_jsonrpc_response_enumerate(task->response, res_id) != 0) {
            goto error;
        }
        *response_message = &task->response->message;
        orange_blob_add_jsonrpc_error(&(*response_message)->buf, JSONRPC_ERROR_INTERNAL_ERROR);
        return 0;
    }

    orange_blob_free(&task->response->message.buf);
    if (orange_blob_init(&task->response->message.buf, 0) != 0) {
        goto error;
    }
    task->response->response_table = orange_blob_open_table(&task->response->message.buf);
    *response_message = &task->response->message;
    orange_blob_add_jsonrpc_error(&(*response_message)->buf, JSONRPC_ERROR_INTERNAL_ERROR);
    return 0;
error:
    _orange_rpc_worker_delete_task(&task);
    return -1;
}

struct orange_blob_policy_buf {
    struct orange_blob_policy * policy;
    size_t size;
};

static int orange_blob_policy_buf_init(struct orange_blob_policy_buf * policy_buf, const size_t size) {
    const size_t bytes = size * sizeof(struct orange_blob_policy);
    struct orange_blob_policy * buf = calloc(1, bytes);
    if (buf == NULL) {
        ERROR("Failed to allocate buffer for blob policies!\n");
        return -1;
    }
    policy_buf->policy = buf;
    policy_buf->size = size;
    return 0;
}

static int orange_blob_policy_buf_check(struct orange_blob_policy_buf * policy_buf, const size_t req_size) {
    if (policy_buf->size < req_size) {
        const size_t new_size = req_size * sizeof(struct orange_blob_policy);
        struct orange_blob_policy * buf = realloc(policy_buf->policy, new_size);
        if (buf == NULL) {
            ERROR("Failed to reallocate buffer for blob policies!\n");
            return -1;
        }
        policy_buf->policy = buf;
        policy_buf->size = req_size;
    }
    return 0;
}

static void orange_blob_policy_buf_free(struct orange_blob_policy_buf * policy_buf) {
    if (policy_buf == NULL) {
        return;
    }
    free(policy_buf->policy);
    policy_buf->policy = NULL;
    policy_buf->size = 0;
}

static int orange_blob_policy_buf_copy(struct orange_blob_policy_buf * policy_buf,
                                       const struct orange_blob_policy * policy,
                                       const size_t policy_size) {
    if (orange_blob_policy_buf_check(policy_buf, policy_size) != 0) {
        return -1;
    }
    memcpy(policy_buf->policy, policy, policy_size * sizeof(struct orange_blob_policy));
    return 0;
}

static void orange_blob_policy_buf_clear(const struct orange_blob_policy_buf * policy_buf, const size_t policy_size) {
    memset(policy_buf->policy, 0x00, policy_size * sizeof(struct orange_blob_policy));
}

static struct orange_jsonrpc_response * _orange_rpc_worker_process_task(const struct orange_rpc_worker * self,
                                                                        struct orange_rpc_task * task,
                                                                        struct orange_blob_policy_buf * policy_buf) {
    const char * object = orange_blob_field_get_string(task->object);
    const char * method = orange_blob_field_get_string(task->method);

    TRACE("Processing task for %s method from %s object. Pending tasks: %zu\n",
          method, object, self->pending_tasks);

    struct orange_message * res = &task->response->message;

    const orange_blob_offset_t method_offset = orange_blob_field_to_offset(&task->args_blob, task->method);

    const struct orange_rpc_method c_impl_id = {
        .blob = &task->args_blob,
        .object_name = orange_blob_field_to_offset(&task->args_blob, task->object),
        .method_name = method_offset
    };

    size_t c_impl_idx = 0;
    if (orange_hashmap_find(&self->c_impl_map, &c_impl_id, &c_impl_idx) == 0) {
        const struct orange_rpc_method * id = orange_hashmap_get_index_key(&self->c_impl_map, c_impl_idx, struct orange_rpc_method);
        const struct orange_rpc_impl * c_impl = orange_hashmap_get_index_value(&self->c_impl_map, c_impl_idx, struct orange_rpc_impl);
        if (orange_blob_policy_buf_copy(policy_buf, c_impl->policy, c_impl->policy_size) != 0) {
            orange_blob_add_jsonrpc_error(&res->buf, JSONRPC_ERROR_INTERNAL_ERROR);
            goto finish;
        }
        if (orange_blob_field_parse_table_values(task->args, policy_buf->policy, c_impl->policy_size, &res->buf) != 0) {
            goto finish;
        }
        if (c_impl->call(id, self->ctx, task->session, policy_buf->policy, &res->buf) < 0) {
            if (_orange_rpc_rebuild_response(task, &res) != 0) {
                orange_blob_policy_buf_clear(policy_buf, c_impl->policy_size);
                return NULL;
            }
        }
        orange_blob_policy_buf_clear(policy_buf, c_impl->policy_size);
        goto finish;
    }
    
    const size_t object_len = orange_blob_field_data_length(task->object) - 1;
    const struct orange_string object_name = { .ptr = (char *)(object), .len = object_len };
    size_t plugin_idx = 0;

#ifdef ORANGE_WITH_LUA
#if !(ORANGE_LUA_LOAD_OBJECTS_ON_DEMAND)
    if (orange_hashmap_find(&self->lua_plugins, &object_name, &plugin_idx) == 0) {
        struct orange_luaobject * plugin = orange_hashmap_get_index_value(&self->lua_plugins, plugin_idx, struct orange_luaobject);
        if (orange_luaobject_call(plugin, task->session, method, task->args, &res->buf) != 0) {
            goto not_found;
        }
        goto finish;
    }
#else
    char plugin_path[PATH_MAX];
    const int snprintf_ret = snprintf(plugin_path, sizeof(plugin_path), "%s/%s.lua", self->plugin_path, object);

    if (snprintf_ret < 0 || snprintf_ret >= sizeof(plugin_path)) {
        ERROR("Plugin path too long!\n");
        orange_blob_add_jsonrpc_error(&res->buf, JSONRPC_ERROR_INTERNAL_ERROR);
    } else {
        struct orange_luaobject plugin = { 0 };

        if (orange_luaobject_new(&plugin, task->object) == 0) {
            if (orange_luaobject_load(&plugin, plugin_path, NULL) == 0) {
                if (orange_luaobject_call(&plugin, task->session, method, task->args, &res->buf) != 0) {
                    orange_luaobject_delete(&plugin)
                    goto not_found;
                }
                orange_luaobject_delete(&plugin);
                goto finish;
            }
            orange_luaobject_delete(&plugin);
            goto not_found;
        } else {
            ERROR("Failed to create new luaobject for plugin: %s!\n", object);
            orange_blob_add_jsonrpc_error(&res->buf, JSONRPC_ERROR_INTERNAL_ERROR);
        }
    }
#endif
#endif
not_found:
#ifdef ORANGE_WITH_UCODE
    if (orange_hashmap_find(&self->ucode_plugins, &object_name, &plugin_idx) == 0) {
        struct orange_ucobject * plugin = orange_hashmap_get_index_value(&self->ucode_plugins, plugin_idx, struct orange_ucobject);
        const struct orange_blob_position method_name_pos = {
            .blob = &task->args_blob, .offset = method_offset
        };
        if (orange_ucobject_call(plugin, task->session, &method_name_pos, task->args, &res->buf) < 0) {
            if (_orange_rpc_rebuild_response(task, &res) != 0) {
                return NULL;
            }
        }
        goto finish;
    }
#endif
    orange_blob_add_jsonrpc_error(&res->buf, JSONRPC_ERROR_METHOD_NOT_FOUND);
finish:
    return task->response;
}

// ReSharper disable once CppParameterMayBeConstPtrOrRef
static void * _orange_rpc_thread(void * _thread) {
    const struct orange_rpc_thread * thread = (const struct orange_rpc_thread *)(_thread);

    char thread_name[32] = { 0 };
    snprintf(thread_name, sizeof(thread_name), "rpc_worker_%u", thread->tid);
    prctl(PR_SET_NAME, thread_name);

    struct orange_blob_policy_buf policy_buf;
    if (orange_blob_policy_buf_init(&policy_buf, 10) != 0) {
        pthread_exit(NULL);
    }

    struct orange_rpc_worker * self = thread->worker;
    pthread_mutex_lock(&self->lock);
    while (!self->shutdown) {
        while (!list_empty(&self->task_queue)) {
            struct orange_rpc_task * task = list_first_entry(&self->task_queue, struct orange_rpc_task, list);
            list_del_init(&task->list);
            self->pending_tasks--;
            pthread_mutex_unlock(&self->lock);

            const struct orange_jsonrpc_response * response = _orange_rpc_worker_process_task(self, task, &policy_buf);
            if (response != NULL) {
                if (orange_jsonrpc_response_complete(task->response) != 0) {
                    ERROR("Failed to complete JSON-RPC response!\n");
                    task->response->status = JSONRPC_RESPONSE_STATUS_ERROR;
                    _orange_rpc_worker_delete_task(&task);
                    pthread_mutex_lock(&self->lock);
                    continue;
                }

                if (g_orange_debug_level >= ORANGE_DBG_TRACE) {
                    char * json = NULL;
                    size_t json_length = 0;
                    if (orange_blob_field_to_formatted_json(orange_blob_field_first_child(
                        orange_blob_head(&task->response->message.buf)),
                        0, &json, &json_length) == 0) {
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
    pthread_mutex_unlock(&self->lock);

    orange_blob_policy_buf_free(&policy_buf);

    TRACE("RPC worker thread #%zu exiting...\n", thread->tid);
    pthread_exit(NULL);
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

    struct dirent * ent;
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

            struct orange_string object_name = { 0 };
            if (orange_string_init(&object_name, name) != 0) {
                ERROR("Failed to create new string for object name!\n");
                continue;
            }

            size_t plugin_idx = 0;

#ifdef ORANGE_WITH_LUA
            if (type == LUA_PLUGIN) {
                object_name.ptr[object_name.len - 4] = '\0';
                object_name.len -= 4;

                TRACE("Loading lua plugin: %s\n", object_name.ptr);

#if !(ORANGE_LUA_LOAD_OBJECTS_ON_DEMAND)
                if (orange_hashmap_emplace(&self->lua_plugins, &object_name, NULL, &plugin_idx) != 0) {
                    ERROR("Duplicate object names in map!\n");
                    orange_string_free(&object_name);
                    continue;
                }

                struct orange_luaobject * plugin = orange_hashmap_get_index_value(&self->lua_plugins, plugin_idx, struct orange_luaobject);
                if (orange_luaobject_new(plugin, object_name.ptr) != 0) {
                    ERROR("Failed to create new luaobject for plugin: %s!\n", filename);
                    orange_hashmap_remove_index(&self->lua_plugins, plugin_idx);
                    orange_string_free(&object_name);
                    continue;
                }

                if (orange_luaobject_load(plugin, filename, &self->signatures) != 0) {
                    ERROR("Could not load plugin %s\n", filename);
                    orange_luaobject_delete(plugin);
                    orange_hashmap_remove_index(&self->lua_plugins, plugin_idx);
                    orange_string_free(&object_name);
                    continue;
                }
    #else
                struct orange_luaobject plugin = { 0 };
                if (orange_luaobject_new(&plugin, object_name.ptr) != 0) {
                    ERROR("Failed to create new luaobject for plugin: %s!\n", filename);

                    orange_string_free(&object_name);
                    continue;
                }

                if (orange_luaobject_load(&plugin, filename, &self->signatures) != 0) {
                    ERROR("Could not load plugin %s\n", filename);

                    if (orange_luaobject_delete(&plugin) != 0) {
                        ERROR("Failed to free state for that failed to load!\n");
                    }

                    orange_string_free(&object_name);
                    continue;
                }

                if (orange_luaobject_delete(&plugin) != 0) {
                    ERROR("Failed to free temporarily loaded plugin!\n");
                }

                if (orange_string_free(&object_name) != 0) {
                    ERROR("Failed to delete object name string!\n");
                }
#endif
            } else {
#endif
#ifdef ORANGE_WITH_UCODE
                object_name.ptr[object_name.len - 3] = '\0';
                object_name.len -= 3;

                TRACE("Loading ucode plugin: %s\n", object_name.ptr);

                if (orange_hashmap_emplace(&self->ucode_plugins, &object_name, NULL, &plugin_idx) != 0) {
                    ERROR("Duplicate object names in map!\n");
                    orange_string_free(&object_name);
                    continue;
                }

                struct orange_ucobject * plugin = orange_hashmap_get_index_value(&self->ucode_plugins, plugin_idx, struct orange_ucobject);
                if (orange_ucobject_init(plugin, object_name.ptr) != 0) {
                    ERROR("Failed to create new luaobject for plugin: %s!\n", filename);
                    orange_hashmap_remove_index(&self->ucode_plugins, plugin_idx);
                    orange_string_free(&object_name);
                    continue;
                }

                if (orange_ucobject_load(plugin, filename, &self->signatures) != 0) {
                    ERROR("Could not load plugin %s\n", filename);
                    orange_ucobject_free(plugin);
                    orange_hashmap_remove_index(&self->ucode_plugins, plugin_idx);
                    continue;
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

static bool _orange_compare_rpc_id(const void * _left, const void * _right) {
    const struct orange_rpc_method * left = (const struct orange_rpc_method *)(_left);
    const struct orange_rpc_method * right = (const struct orange_rpc_method *)(_right);
    const struct orange_blob_field * left_object = orange_blob_offset_to_field(left->blob, left->object_name);
    const struct orange_blob_field * right_object = orange_blob_offset_to_field(right->blob, right->object_name);
    if (left_object->meta != right_object->meta) {
        return false;
    }
    const struct orange_blob_field * left_method = orange_blob_offset_to_field(left->blob, left->method_name);
    const struct orange_blob_field * right_method = orange_blob_offset_to_field(right->blob, right->method_name);
    if (left_method->meta != right_method->meta) {
        return false;
    }
    if (strcmp(orange_blob_field_get_string(left_object),
        orange_blob_field_get_string(right_object)) != 0) {
        return false;
    }
    return strcmp(orange_blob_field_get_string(left_method),
        orange_blob_field_get_string(right_method)) == 0;
}

static uint64_t _orange_hash_rpc_id(const void * key) {
    const struct orange_rpc_method * id = (const struct orange_rpc_method *)(key);
    const struct orange_blob_field * object = orange_blob_offset_to_field(id->blob, id->object_name);
    const size_t object_len = orange_blob_field_data_length(object) - 1;
    uint64_t hash = noncryptographic_hash(orange_blob_field_get_string(object), object_len);
    const struct orange_blob_field * method = orange_blob_offset_to_field(id->blob, id->method_name);
    const size_t method_len = orange_blob_field_data_length(method) - 1;
    hash ^= noncryptographic_hash(orange_blob_field_get_string(method), method_len);
    hash *= 0x9e3779b97f4a7c15ull;
    hash ^= (hash << 33) | (hash >> 31);
    hash *= 0xff51afd7ed558ccdull;
    hash ^= (hash << 29) | (hash >> 35);
    return hash;
}

struct __attribute__((aligned(8))) _orange_blob_offset {
    orange_blob_offset_t offset;
};

int orange_rpc_worker_new(struct orange_rpc_worker ** out, const orange_server_t websocket_server, struct orange * ctx,
                          const char * plugin_path, const size_t num_threads) {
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

    if (orange_hashmap_init(&worker->c_impl_map, sizeof(struct orange_rpc_method), sizeof(struct orange_rpc_impl),
        _orange_compare_rpc_id, _orange_hash_rpc_id) != 0) {
        ERROR("Failed to create new hashmap for c implementations!\n");

        free(worker->plugin_path);

        pthread_mutex_destroy(&worker->lock);
        pthread_cond_destroy(&worker->task_ready);

        free(worker);

        return -1;
    }

    if (orange_blob_init(&worker->signatures,  0) != 0) {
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

        orange_blob_free(&worker->signatures);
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
        orange_blob_free(&worker->signatures);
        orange_hashmap_free(&worker->c_impl_map);

        free(worker->plugin_path);

        pthread_mutex_destroy(&worker->lock);
        pthread_cond_destroy(&worker->task_ready);

        free(worker);

        return -1;
    }
#endif

    const orange_blob_offset_t signature_table = orange_blob_open_table(&worker->signatures);

    if (orange_rpc_impl_publish_apis(&worker->c_impl_map, &worker->signatures) != 0) {
        ERROR("Failed to publish C api implementations!\n");
        goto error;
    }

#if defined(ORANGE_WITH_LUA) || defined(ORANGE_WITH_UCODE)
    if (_orange_load_plugins(worker, worker->plugin_path, NULL) != 0) {
        ERROR("Failed to load plugins!\n");
        goto error;
    }
#endif

    orange_blob_close_table(&worker->signatures, signature_table);

    size_t num_blob_policies = 0;
    orange_hashmap_for_each_not_empty(&worker->c_impl_map, i) {
        const struct orange_rpc_impl * impl = orange_hashmap_get_index_value(&worker->c_impl_map, i, const struct orange_rpc_impl);
        num_blob_policies += impl->policy_size;
    }
    const size_t blob_policy_buf_size = num_blob_policies * sizeof(struct orange_blob_policy);
    size_t policy_buf_size = blob_policy_buf_size;
#ifdef ORANGE_WITH_UCODE
    size_t num_ucode_policies = 0;
    orange_hashmap_for_each_not_empty(&worker->ucode_plugins, i) {
        const struct orange_ucobject * object = orange_hashmap_get_index_value(&worker->ucode_plugins, i, const struct orange_ucobject);
        orange_hashmap_for_each_not_empty(&object->functions, j) {
            const struct orange_ucfunction * func = orange_hashmap_get_index_value(&object->functions, j, const struct orange_ucfunction);
            num_ucode_policies += func->policy_size;
        }
    }
    policy_buf_size += num_ucode_policies * sizeof(struct orange_ucpolicy);
#endif
    worker->policies = calloc(1, policy_buf_size);
    if (worker->policies == NULL) {
        ERROR("Failed to allocate memory for method policies!\n");
        goto error;
    }
    struct orange_blob_policy * policy_pos = (struct orange_blob_policy *)(worker->policies);
    orange_hashmap_for_each_not_empty(&worker->c_impl_map, i) {
        struct orange_rpc_impl * impl = orange_hashmap_get_index_value(&worker->c_impl_map, i, struct orange_rpc_impl);
        if (impl->impl_policy == NULL) {
            continue;
        }
        size_t policy_idx = 0;
        for (; policy_idx < impl->policy_size; ++policy_idx) {
            const struct orange_rpc_impl_policy * impl_policy = &impl->impl_policy[policy_idx];
            struct orange_blob_policy * p = &policy_pos[policy_idx];
            const struct orange_blob_field * name_field = orange_blob_offset_to_field(&worker->signatures, impl_policy->name_offset);
            p->name = orange_blob_field_get_string(name_field);
            p->flags = impl_policy->flags;
            p->type = impl_policy->type;
        }
        free(impl->impl_policy);
        impl->policy = policy_pos;
        policy_pos += policy_idx;
    }
#ifdef ORANGE_WITH_UCODE
    struct orange_ucpolicy * ucpolicy_pos = (struct orange_ucpolicy *)(worker->policies + blob_policy_buf_size);
    orange_hashmap_for_each_not_empty(&worker->ucode_plugins, i) {
        const struct orange_ucobject * object = orange_hashmap_get_index_value(&worker->ucode_plugins, i, const struct orange_ucobject);
        orange_hashmap_for_each_not_empty(&object->functions, j) {
            const struct orange_blob_position * name = orange_hashmap_get_index_key(&object->functions, j, const struct orange_blob_position);
            struct orange_ucfunction * func = orange_hashmap_get_index_value(&object->functions, j, struct orange_ucfunction);
            func->name = orange_blob_field_get_string(orange_blob_position_to_field(name));
            size_t policy_idx = 0;
            for (; policy_idx < func->policy_size; ++policy_idx) {
                const struct orange_ucfunction_policy * func_policy = &func->func_policy[policy_idx];
                struct orange_ucpolicy * p = &ucpolicy_pos[policy_idx];
                const struct orange_blob_field * name_field = orange_blob_offset_to_field(&worker->signatures, func_policy->name_offset);
                p->name = orange_blob_field_get_string(name_field);
                p->flags = func_policy->flags;
                p->type = func_policy->type;
            }
            free(func->func_policy);
            func->policy = ucpolicy_pos;
            ucpolicy_pos += policy_idx;
        }
    }
#endif

    for (size_t i = 0; i < num_threads; ++i) {
        struct orange_rpc_thread * thread = calloc(1, sizeof(struct orange_rpc_thread));
        thread->tid = i;
        thread->worker = worker;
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

    struct orange_rpc_thread * thread;
    struct orange_rpc_thread * tmp_thread;

    size_t joined_threads = 0;
    list_for_each_entry_safe(thread, tmp_thread, &worker->threads, list) {
        if (pthread_join(thread->pthread, NULL) != 0) {
            ERROR("Failed to join worker thread #%u!\n", thread->tid);
        }
        free(thread);
        joined_threads++;
    }

    pthread_mutex_destroy(&worker->lock);
    pthread_cond_destroy(&worker->task_ready);

    free(worker->policies);
    orange_hashmap_free(&worker->c_impl_map);

#ifdef ORANGE_WITH_LUA
#if !(ORANGE_LUA_LOAD_OBJECTS_ON_DEMAND)
    orange_hashmap_for_each_not_empty(&worker->lua_plugins, i) {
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
    orange_hashmap_for_each_not_empty(&worker->ucode_plugins, i) {
        struct orange_ucobject * plugin = orange_hashmap_get_index_value(&worker->ucode_plugins, i, struct orange_ucobject);
        orange_ucobject_free(plugin);
    }
    orange_hashmap_free(&worker->ucode_plugins);
#endif

    orange_blob_free(&worker->signatures);

    struct orange_rpc_task * task = NULL;
    struct orange_rpc_task * tmp_task = NULL;

    list_for_each_entry_safe(task, tmp_task, &worker->task_queue, list) {
        _orange_rpc_worker_delete_task(&task);
    }

    free(worker->plugin_path);
    free(worker);

    *self = NULL;

    INFO("Joined %zu RPC worker threads.\n", joined_threads);
}

struct orange_jsonrpc_response * orange_rpc_worker_process_task(const struct orange_rpc_worker * self, struct orange_rpc_task * task) {
    struct orange_blob_policy_buf policy_buf;
    if (orange_blob_policy_buf_init(&policy_buf, 10) != 0) {
        return NULL;
    }
    struct orange_jsonrpc_response * ret = _orange_rpc_worker_process_task(self, task, &policy_buf);
    orange_blob_policy_buf_free(&policy_buf);
    return ret;
}

int orange_rpc_worker_create_task(struct orange_rpc_worker * worker, struct orange_session * session, struct orange_blob * args_blob,
                                  const struct orange_blob_field * object, const struct orange_blob_field * method,
                                  const struct orange_blob_field * args, struct orange_jsonrpc_response * response) {
    struct orange_rpc_task * task = calloc(1, sizeof(struct orange_rpc_task));
    if (task == NULL) {
        ERROR("Failed to allocate task!\n");
        orange_blob_free(args_blob);
        response->status = JSONRPC_RESPONSE_STATUS_ERROR;
        orange_jsonrpc_response_delete(&response);
        return -1;
    }

    task->session = session;
    memcpy(&task->args_blob, args_blob, sizeof(struct orange_blob));
    task->object = object;
    task->method = method;
    task->args = args;
    task->response = response;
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
    const bool pattern = filter != NULL && !(filter[0] == '*' && filter[1] == '\0');

    const struct orange_blob_field * signatures = orange_blob_field_first_child(orange_blob_head(&self->signatures));

    const struct orange_blob_field * object_name;
    const struct orange_blob_field * object;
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
            const struct orange_blob_field * method_name;
            const struct orange_blob_field * method_signature;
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
