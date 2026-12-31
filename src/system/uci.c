//
// Created by Riley J. Theriault (she/her) on 12/4/26.
// Email: rileyjtheriault@gmail.com
//

#include "system/uci.h"

#include <uci.h>
#include <stdlib.h>

#include "internal.h"
#include "rpc/orange_session.h"
#include "blobpack/orange_blob.h"
#include "rpc/impl/orange_rpc_impl.h"

pthread_mutex_t g_uci_lock = PTHREAD_MUTEX_INITIALIZER;

static int _orange_uci_section_to_blob(const struct uci_section * section, const size_t index, struct orange_blob * blob) {
    const orange_blob_offset_t section_table = orange_blob_check_open_table(blob, section->e.name, section_table, error);

    orange_blob_check_put_bool(blob, ".anonymous", section->anonymous, error);
    orange_blob_check_put_string(blob, ".type", section->type, error);
    orange_blob_check_put_string(blob, ".name", section->e.name, error);
    orange_blob_check_put_uint(blob, ".index", index, error);

    struct uci_element * option_element;
    uci_foreach_element(&section->options, option_element){
        const struct uci_option * option = uci_to_option(option_element);

        switch (option->type) {
            case UCI_TYPE_STRING: {
                orange_blob_check_put_string(blob, option->e.name, option->v.string, error);
                break;
            }
            case UCI_TYPE_LIST: {
                const orange_blob_offset_t array = orange_blob_check_open_array(blob, option->e.name, array, error);

                const struct uci_element * element;
                uci_foreach_element(&option->v.list, element) {
                    if (orange_blob_put_string(blob, element->name) == NULL) {
                        goto error;
                    }
                }

                orange_blob_close_array(blob, array);
                break;
            }
            default: {
                break;
            }
        }
    }

    orange_blob_close_table(blob, section_table);
    return 0;

error:
    return -1;
}

static int _orange_uci_config_to_blob(const struct uci_package * package, const char * config, struct orange_blob * blob,
                                      struct orange_session /* nullable */  * session) {
    const orange_blob_offset_t package_table = orange_blob_open_table(blob);
    if (package_table == ORANGE_BLOB_INVALID_OFFSET) {
        goto error;
    }

    const orange_blob_offset_t section_table = orange_blob_check_open_table(blob, "values", section_table, error);

    size_t index = 0;
    struct uci_element * element;
    uci_foreach_element(&package->sections, element) {
        if (session != NULL) {
            bool access = false;
            if (orange_session_access(session, "uci", config, element->name, "r", &access) != 0 || !access) {
                continue;
            }
        }

        if (_orange_uci_section_to_blob(uci_to_section(element), index, blob) != 0) {
            goto error;
        }

        index++;
    }

    orange_blob_close_table(blob, section_table);
    orange_blob_close_table(blob, package_table);
    return 0;
error:
    return -1;
}

int orange_uci_load_config(const char * config, struct orange_blob * blob, struct orange_session /* nullable */ * session) {
    pthread_mutex_lock(&g_uci_lock);

    if (session != NULL) {
        bool access = false;
        if (orange_session_access(session, "uci", config, "*", "r", &access) != 0 || !access) {
            pthread_mutex_unlock(&g_uci_lock);
            return 1;
        }
    }

    struct uci_context * context = uci_alloc_context();
    if (context == NULL) {
        ERROR("Failed to allocate new uci context!\n");
        pthread_mutex_unlock(&g_uci_lock);
        return -1;
    }

    struct uci_package * package = NULL;
    const struct uci_ptr ptr = { .package = config };

    if (uci_load(context, ptr.package, &package) != 0) {
        ERROR("Failed to load config for package %s!\n", config);
        goto error;
    }

    if (package == NULL) {
        ERROR("Failed to load uci config for package: %s!\n", config);
        goto error;
    }

    if (_orange_uci_config_to_blob(package, config, blob, session) != 0) {
        goto error;
    }

    uci_free_context(context);
    pthread_mutex_unlock(&g_uci_lock);
    return 0;

error:
    uci_free_context(context);
    pthread_mutex_unlock(&g_uci_lock);
    return -1;
}

int orange_uci_configs(struct orange_blob * blob, struct orange_session * session) {
    pthread_mutex_lock(&g_uci_lock);

    struct uci_context * context = uci_alloc_context();
    if (context == NULL) {
        ERROR("Failed to allocate new uci context!\n");
        pthread_mutex_unlock(&g_uci_lock);
        return -1;
    }

    char ** configs = NULL;

    if (uci_list_configs(context, &configs) != UCI_OK || configs == NULL) {
        ERROR("Failed to list uci configs!\n");
        goto error;
    }

    const orange_blob_offset_t result_table = orange_blob_open_table(blob);
    if (result_table == ORANGE_BLOB_INVALID_OFFSET) {
        goto error;
    }

    const orange_blob_offset_t configs_array = orange_blob_check_open_array(blob, "configs", configs_array, error);

    for (char ** ptr = configs; *ptr != NULL; ++ptr) {
        const char * config = *ptr;

        if (session != NULL) {
            bool access = false;
            if (orange_session_access(session, "uci", config, "*", "r", &access) != 0 || !access) {
                continue;
            }
        }

        if (orange_blob_put_string(blob, config) == NULL) {
            goto error;
        }
    }

    if (configs != NULL) {
        free(configs);
    }

    orange_blob_close_array(blob, configs_array);
    orange_blob_close_table(blob, result_table);

    uci_free_context(context);
    pthread_mutex_unlock(&g_uci_lock);
    return 0;

error:
    uci_free_context(context);
    pthread_mutex_unlock(&g_uci_lock);
    return -1;
}

static int _orange_uci_modify_options(struct uci_package * package, struct uci_section * section, const struct orange_blob_field * modified_section,
    struct uci_context * context, const bool exist_ok, const bool create_if_not_exist) {

    int ret = 0;

    const struct orange_blob_field * modified_option_key;
    const struct orange_blob_field * modified_option_value;
    orange_blob_field_for_each_kv(modified_section, modified_option_key, modified_option_value) {
        if (orange_blob_field_type(modified_option_key) != ORANGE_BLOB_FIELD_STRING) {
            continue;
        }
        const char * modified_option_name = orange_blob_field_get_string(modified_option_key);
        if (strlen(modified_option_name) == 0 || modified_option_name[0] == '.') {
            continue;
        }

        struct uci_ptr ptr = { 0 };
        ptr.p = package;
        ptr.s = section;

        struct uci_element * option_element;
        uci_foreach_element(&section->options, option_element) {
            struct uci_option * option = uci_to_option(option_element);

            if (option->e.name != NULL && strcmp(option->e.name, modified_option_name) == 0) {
                ptr.o = option;
                break;
            }
        }

        if (!exist_ok && ptr.o != NULL) {
            ERROR("Option %s.%s.%s already exists!\n", package->e.name, section->e.name, modified_option_name);
            ret |= -1;
            continue;
        }

        if (ptr.o == NULL) {
            if (!create_if_not_exist) {
                ERROR("Option %s.%s.%s does not exist!\n", package->e.name, section->e.name, modified_option_name);
                ret |= -1;
                continue;
            }

            ptr.option = modified_option_name;
        }

        DEBUG("Setting option: %s.%s.%s\n", package->e.name, section->e.name, modified_option_name);

        switch (orange_blob_field_type(modified_option_value)) {
            case ORANGE_BLOB_FIELD_STRING: {
                ptr.value = orange_blob_field_get_string(modified_option_value);
                if (uci_set(context, &ptr) != UCI_OK) {
                    ERROR("Failed to modify option: %s.%s.%s!\n", package->e.name, section->e.name, modified_option_name);
                    ret |= -1;
                }
                break;
            }
            case ORANGE_BLOB_FIELD_ARRAY: {
                if (ptr.o != NULL) {
                    uci_delete(context, &ptr);
                }

                const struct orange_blob_field * item;
                orange_blob_field_for_each_child(modified_option_value, item) {
                    ptr.value = orange_blob_field_get_string(item);
                    if (uci_add_list(context, &ptr) != UCI_OK) {
                        ERROR("Failed to add item to option list: %s.%s.%s!\n", package->e.name, section->e.name, modified_option_name);
                        ret |= -1;
                    }
                }

                break;
            }
            default: {
                break;
            }
        }
    }

    return ret;
}

int orange_uci_modify_sections(const char * config_name, const struct orange_blob_field * modified_config, const bool exist_ok,
    const bool create_if_not_exist, struct orange_session /* nullable */ * session) {
    pthread_mutex_lock(&g_uci_lock);

    bool access;
    if (session != NULL) {
        access = false;
        if (orange_session_access(session, "uci", config_name,
            "*", "w", &access) != 0 || !access) {
            pthread_mutex_unlock(&g_uci_lock);
            return 1;
        }
    }

    struct uci_context * context = uci_alloc_context();
    if (context == NULL) {
        ERROR("Failed to allocate uci context!\n");
        pthread_mutex_unlock(&g_uci_lock);
        return -1;
    }

    struct uci_package * package = NULL;
    const struct uci_ptr package_ptr = { .package = config_name };
    if (uci_load(context, package_ptr.package, &package) != 0) {
        ERROR("Failed to load config for package %s!\n", config_name);
        uci_free_context(context);
        pthread_mutex_unlock(&g_uci_lock);
        return -1;
    }

    int ret = 0;

    const struct orange_blob_field * modified_section_key;
    const struct orange_blob_field * modified_section_value;
    orange_blob_field_for_each_kv(modified_config, modified_section_key, modified_section_value) {
        if (orange_blob_field_type(modified_section_key) != ORANGE_BLOB_FIELD_STRING) {
            continue;
        }
        if (orange_blob_field_type(modified_section_value) != ORANGE_BLOB_FIELD_TABLE) {
            continue;
        }
        const char * modified_section_name = orange_blob_field_get_string(modified_section_key);
        if (strlen(modified_section_name) == 0 || modified_section_name[0] == '.') {
            continue;
        }

        if (session != NULL) {
            access = false;
            if (orange_session_access(session, "uci", config_name,
                modified_section_name, "w", &access) != 0 || !access) {
                continue;
            }
        }

        // ReSharper disable once CppInitializedValueIsAlwaysRewritten
        struct uci_section * section = NULL;
        struct uci_element * section_element;
        uci_foreach_element(&package->sections, section_element) {
            struct uci_section * config_section = uci_to_section(section_element);

            if (config_section->e.name != NULL && strcmp(config_section->e.name, modified_section_name) == 0) {
                section = config_section;
                break;
            }
        }

        if (section == NULL) {
            if (!create_if_not_exist) {
                ERROR("_orange_uci_modify_sections: Section %s.%s does not exist!\n", config_name, modified_section_name);
                ret |= -1;
                continue;
            }

            const struct orange_blob_field * modified_option_key;
            const struct orange_blob_field * modified_option_value;
            const char * type = NULL;
            orange_blob_field_for_each_kv(modified_section_value, modified_option_key, modified_option_value) {
                if (orange_blob_field_type(modified_option_key) != ORANGE_BLOB_FIELD_STRING) {
                    continue;
                }
                if (orange_blob_field_type(modified_option_value) != ORANGE_BLOB_FIELD_STRING) {
                    continue;
                }
                const char * modified_option_name = orange_blob_field_get_string(modified_option_key);
                if (strcmp(modified_option_name, ".type") != 0) {
                    continue;
                }
                type = orange_blob_field_get_string(modified_option_value);
                break;
            }

            struct uci_ptr ptr = { 0 };
            ptr.p = package;
            ptr.section = modified_section_name;
            ptr.value = type == NULL ? modified_section_name : type;

            if (uci_set(context, &ptr) != UCI_OK) {
                ERROR("Failed to create new section!\n");
                ret |= -1;
                continue;
            }

            section = ptr.s;
        }

        ret |= _orange_uci_modify_options(package, section, modified_section_value, context, exist_ok, create_if_not_exist);
    }

    if (ret == 0) {
        if (uci_save(context, package) != UCI_OK) {
            ERROR("Failed to save changes!\n");
            ret |= -1;
        }
    }

    uci_free_context(context);
    pthread_mutex_unlock(&g_uci_lock);

    return ret;
}

static int _orange_uci_delete_options(struct uci_package * package, struct uci_section * section,
    const struct orange_blob_field * deleted_options, struct uci_context * context) {

    int ret = 0;

    const struct orange_blob_field * deleted_option;
    orange_blob_field_for_each_child(deleted_options, deleted_option) {
        if (orange_blob_field_type(deleted_option) != ORANGE_BLOB_FIELD_STRING) {
            continue;
        }
        const char * deleted_option_name = orange_blob_field_get_string(deleted_option);
        if (strlen(deleted_option_name) == 0 || deleted_option_name[0] == '.') {
            continue;
        }

        struct uci_ptr ptr = { 0 };
        ptr.p = package;
        ptr.s = section;

        struct uci_element * option_element;
        uci_foreach_element(&section->options, option_element) {
            struct uci_option * option = uci_to_option(option_element);
            if (option->e.name != NULL && strcmp(option->e.name, deleted_option_name) == 0) {
                ptr.o = option;
                break;
            }
        }

        if (ptr.o == NULL) {
            ERROR("Option %s.%s.%s does not exist!\n", package->e.name, section->e.name, deleted_option_name);
            ret |= -1;
            continue;
        }

        DEBUG("Deleting option: %s.%s.%s\n", package->e.name, section->e.name, deleted_option_name);

        if (uci_delete(context, &ptr) != UCI_OK) {
            ERROR("Failed to delete option: %s.%s.%s!\n", package->e.name, section->e.name, deleted_option_name);
        }
    }

    return ret;
}

int orange_uci_delete_sections(const char * config_name, const struct orange_blob_field * deleted_config,
                               struct orange_session /* nullable */ * session) {
    pthread_mutex_lock(&g_uci_lock);

    bool access;
    if (session != NULL) {
        access = false;
        if (orange_session_access(session, "uci", config_name,
            "*", "w", &access) != 0 || !access) {
            pthread_mutex_unlock(&g_uci_lock);
            return 1;
        }
    }

    struct uci_context * context = uci_alloc_context();
    if (context == NULL) {
        ERROR("Failed to allocate uci context!\n");
        pthread_mutex_unlock(&g_uci_lock);
        return -1;
    }

    struct uci_package * package = NULL;
    const struct uci_ptr package_ptr = { .package = config_name };
    if (uci_load(context, package_ptr.package, &package) != 0) {
        ERROR("Failed to load UCI config for package %s!\n", config_name);
        uci_free_context(context);
        pthread_mutex_unlock(&g_uci_lock);
        return -1;
    }

    int ret = 0;

    const struct orange_blob_field * section_key;
    const struct orange_blob_field * section_value;
    orange_blob_field_for_each_kv(deleted_config, section_key, section_value) {
        if (orange_blob_field_type(section_key) != ORANGE_BLOB_FIELD_STRING) {
            continue;
        }
        const char * section_name = orange_blob_field_get_string(section_key);
        if (strlen(section_name) == 0 || section_name[0] == '.') {
            continue;
        }

        if (session != NULL) {
            access = false;
            if (orange_session_access(session, "uci", config_name,
                section_name, "w", &access) || !access) {
                continue;
            }
        }

        // ReSharper disable once CppInitializedValueIsAlwaysRewritten
        struct uci_section * section = NULL;
        struct uci_element * section_element;
        uci_foreach_element(&package->sections, section_element) {
            struct uci_section * config_section = uci_to_section(section_element);

            if (config_section->e.name != NULL && strcmp(config_section->e.name, section_name) == 0) {
                section = config_section;
                break;
            }
        }

        if (section == NULL) {
            ERROR("Section %s.%s does not exist!\n", config_name, section_name);
            ret |= -1;
            continue;
        }

        switch (orange_blob_field_type(section_value)) {
            case ORANGE_BLOB_FIELD_ARRAY: {
                ret |= _orange_uci_delete_options(package, section, section_value, context);
                break;
            }
            case ORANGE_BLOB_FIELD_STRING: {
                if (strcmp(orange_blob_field_get_string(section_value), "*") != 0) {
                    ERROR("Deletions must be passed as array or '*' for whole section!\n");
                    ret |= -1;
                    continue;
                }

                DEBUG("Deleting section: %s.%s\n", config_name, section_name);

                struct uci_ptr ptr = { 0 };
                ptr.p = package;
                ptr.s = section;

                if (uci_delete(context, &ptr) != UCI_OK) {
                    ERROR("Failed to delete section: %s.%s!\n", config_name, section_name);
                    ret |= -1;
                }

                break;
            }
            default: {
                break;
            }
        }
    }

    if (ret == 0) {
        if (uci_save(context, package) != UCI_OK) {
            ERROR("Failed to save changes!\n");
            ret |= -1;
        }
    }

    uci_free_context(context);
    pthread_mutex_unlock(&g_uci_lock);

    return ret;
}

int orange_uci_commit(const char * config_name, const bool overwrite, struct orange_session /* nullable */ * session) {
    pthread_mutex_lock(&g_uci_lock);

    if (session != NULL) {
        bool access = false;
        if (orange_session_access(session, "uci", config_name,
            "*", "w", &access) != 0 || !access) {
            pthread_mutex_unlock(&g_uci_lock);
            return 1;
        }
    }

    struct uci_context * context = uci_alloc_context();
    if (context == NULL) {
        ERROR("Failed to allocate uci context!\n");
        pthread_mutex_unlock(&g_uci_lock);
        return -1;
    }

    struct uci_package * package = NULL;
    const struct uci_ptr package_ptr = { .package = config_name };
    if (uci_load(context, package_ptr.package, &package) != 0) {
        ERROR("Failed to load UCI config for package %s!\n", config_name);
        uci_free_context(context);
        pthread_mutex_unlock(&g_uci_lock);
        return -1;
    }

    if (uci_commit(context, &package, overwrite) != UCI_OK) {
        ERROR("Failed to commit uci config changes for config: %s!\n", config_name);
        goto error;
    }

    uci_free_context(context);
    pthread_mutex_unlock(&g_uci_lock);
    return 0;

error:
    uci_free_context(context);
    pthread_mutex_unlock(&g_uci_lock);
    return -1;
}