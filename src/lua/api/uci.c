//
// Created by Riley J. Theriault (she/her) on 11/1/26.
// Email: rileyjtheriault@gmail.com
//

#include "uci.h"

#include <uci.h>
#include <lauxlib.h>

#include "../orange_lua.h"
#include "../../blobpack/blob.h"
#include "../../utils/internal.h"

static void _orange_uci_option_to_blob(const struct uci_option * option, struct orange_blob * buf) {
    switch (option->type) {
        case UCI_TYPE_STRING: {
            orange_blob_put_string(buf, option->v.string);
            break;
        }
        case UCI_TYPE_LIST: {
            const orange_blob_offset_t array_offset = orange_blob_open_array(buf);

            const struct uci_element * element = NULL;
            uci_foreach_element(&option->v.list, element) {
                orange_blob_put_string(buf, element->name);
            }

            orange_blob_close_array(buf, array_offset);
            break;
        }
        default: {
            break;
        }
    }
}

static void _orange_uci_section_to_blob(const struct uci_section * section, const char * name, const size_t index, struct orange_blob * buf) {
    orange_blob_put_string(buf, section->e.name);
    const orange_blob_offset_t section_table = orange_blob_open_table(buf);

    orange_blob_put_string(buf, ".anonymous");
    orange_blob_put_bool(buf, section->anonymous);
    orange_blob_put_string(buf, ".type");
    orange_blob_put_string(buf, section->type);
    orange_blob_put_string(buf, ".name");
    orange_blob_put_string(buf, section->e.name);
    orange_blob_put_string(buf, ".index");
    orange_blob_put_int(buf, index);

    struct uci_element * element = NULL;
    uci_foreach_element(&section->options, element){
        const struct uci_option * option = uci_to_option(element);
        orange_blob_put_string(buf, option->e.name);
        _orange_uci_option_to_blob(option, buf);
    }

    orange_blob_close_table(buf, section_table);
}

static void _uci_config_to_blob(const struct uci_package * package, const char * name, struct orange_blob * buf) {
    struct uci_element * element = NULL;
    size_t index = 0;

    const orange_blob_offset_t package_table = orange_blob_open_table(buf);
    orange_blob_put_string(buf, "values");

    const orange_blob_offset_t section_table = orange_blob_open_table(buf);
    uci_foreach_element(&package->sections, element) {
        _orange_uci_section_to_blob(uci_to_section(element), element->name, index, buf);
        index++;
    }

    orange_blob_close_table(buf, section_table);

    orange_blob_close_table(buf, package_table);
}

static int _orange_uci_load_config(const char * config, struct orange_blob * buf) {
    struct uci_context * context = uci_alloc_context();
    if (context == NULL) {
        ERROR("_orange_uci_load_config: Failed to allocate new uci context!\n");
        return -1;
    }

    struct uci_package * package = NULL;
    const struct uci_ptr ptr = { .package = config };

    if (uci_load(context, ptr.package, &package) != 0) {
        ERROR("_orange_uci_load_config: Failed to load config for package %s!\n", config);
    }

    if (package == NULL) {
        ERROR("_orange_uci_load_config: Failed to load uci config for package: %s!\n", config);
        uci_free_context(context);
        return -1;
    }

    _uci_config_to_blob(package, config, buf);

    uci_free_context(context);

    return 0;
}

static int _orange_uci_configs(struct orange_blob * buf) {
    struct uci_context * context = uci_alloc_context();
    if (context == NULL) {
        ERROR("_orange_uci_configs: Failed to allocate new uci context!\n");
        return -1;
    }

    char ** configs = NULL;

    if (uci_list_configs(context, &configs) != UCI_OK || configs == NULL) {
        ERROR("_orange_uci_configs: Failed to list uci configs!\n");

        uci_free_context(context);

        return -1;
    }

    const orange_blob_offset_t result_table = orange_blob_open_table(buf);
    orange_blob_put_string(buf, "configs");

    const orange_blob_offset_t configs_array = orange_blob_open_array(buf);

    for (char ** ptr = configs; *ptr != NULL; ++ptr) {
        orange_blob_put_string(buf, *ptr);
    }

    if (configs != NULL) {
        free(configs);
    }

    orange_blob_close_array(buf, configs_array);
    orange_blob_close_table(buf, result_table);

    uci_free_context(context);

    return 0;
}

static int _orange_uci_modify_options(struct uci_package * package, struct uci_section * section, const struct orange_blob_field * modified_section,
    struct uci_context * context, const bool exist_ok, const bool create_if_not_exist) {

    int ret = 0;

    const struct orange_blob_field * modified_option_key = NULL;
    const struct orange_blob_field * modified_option_value = NULL;

    orange_blob_field_for_each_kv(modified_section, modified_option_key, modified_option_value) {
        if (orange_blob_field_get_type(modified_option_key) != BLOB_FIELD_STRING) {
            continue;
        }

        const char * modified_option_name = orange_blob_field_get_string(modified_option_key);
        if (modified_option_name == NULL || strlen(modified_option_name) == 0 || modified_option_name[0] == '.') {
            continue;
        }

        struct uci_ptr ptr = { 0 };
        ptr.p = package;
        ptr.s = section;

        struct uci_element * option_element = NULL;

        uci_foreach_element(&section->options, option_element) {
            struct uci_option * option = uci_to_option(option_element);

            if (option->e.name != NULL && strcmp(option->e.name, modified_option_name) == 0) {
                ptr.o = option;
                break;
            }
        }

        if (!exist_ok && ptr.o != NULL) {
            ERROR("_orange_uci_modify_options: Option %s.%s.%s already exists!\n", package->e.name, section->e.name, modified_option_name);
            ret |= -1;
            continue;
        }

        if (ptr.o == NULL) {
            if (!create_if_not_exist) {
                ERROR("_orange_uci_modify_options: Option %s.%s.%s does not exist!\n", package->e.name, section->e.name, modified_option_name);
                ret |= -1;
                continue;
            }

            ptr.option = modified_option_name;
        }

        DEBUG("_orange_uci_modify_options: Setting option: %s.%s.%s\n", package->e.name, section->e.name, modified_option_name);

        switch (orange_blob_field_get_type(modified_option_value)) {
            case BLOB_FIELD_STRING: {
                ptr.value = orange_blob_field_get_string(modified_option_value);

                if (uci_set(context, &ptr) != UCI_OK) {
                    ERROR("_orange_uci_modify_options: Failed to modify option: %s.%s.%s!\n", package->e.name, section->e.name, modified_option_name);
                    ret |= -1;
                }

                break;
            }
            case BLOB_FIELD_ARRAY: {
                if (ptr.o != NULL) {
                    uci_delete(context, &ptr);
                }

                const struct orange_blob_field * item = NULL;

                orange_blob_field_for_each_child(modified_option_value, item) {
                    ptr.value = orange_blob_field_get_string(item);

                    if (uci_add_list(context, &ptr) != UCI_OK) {
                        ERROR("_orange_uci_modify_options: Failed to add item to option list: %s.%s.%s!\n", package->e.name, section->e.name, modified_option_name);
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

static int _orange_uci_modify_sections(const char * config_name, const struct orange_blob_field * modified_config, const bool exist_ok, const bool create_if_not_exist) {
    if (config_name == NULL || modified_config == NULL) {
        ERROR("_orange_uci_add_sections: Param is null!\n");
        return -1;
    }

    struct uci_context * context = uci_alloc_context();
    if (context == NULL) {
        ERROR("_orange_uci_add_sections: Failed to allocate uci context!\n");
        return -1;
    }

    struct uci_package * package = NULL;
    const struct uci_ptr package_ptr = { .package = config_name };

    if (uci_load(context, package_ptr.package, &package) != 0) {
        ERROR("_orange_uci_add_options: Failed to load config for package %s!\n", config_name);

        uci_free_context(context);

        return -1;
    }

    int ret = 0;

    const struct orange_blob_field * modified_section_key = NULL;
    const struct orange_blob_field * modified_section_value = NULL;

    orange_blob_field_for_each_kv(modified_config, modified_section_key, modified_section_value) {
        if (orange_blob_field_get_type(modified_section_key) != BLOB_FIELD_STRING) {
            continue;
        }

        if (orange_blob_field_get_type(modified_section_value) != BLOB_FIELD_TABLE) {
            continue;
        }

        const char * modified_section_name = orange_blob_field_get_string(modified_section_key);
        if (modified_section_name == NULL || strlen(modified_section_name) == 0 || modified_section_name[0] == '.') {
            continue;
        }

        struct uci_section * section = NULL;

        struct uci_element * section_element = NULL;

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

            struct uci_ptr ptr = { 0 };
            ptr.p = package;
            ptr.section = modified_section_name;
            ptr.value = modified_section_name;

            if (uci_set(context, &ptr) != UCI_OK) {
                ERROR("_orange_uci_add_sections: Failed to create new section!\n");
                ret |= -1;
                continue;
            }

            section = ptr.s;
        }

        ret |= _orange_uci_modify_options(package, section, modified_section_value, context, exist_ok, create_if_not_exist);
    }

    if (ret == 0) {
        if (uci_save(context, package) != UCI_OK) {
            ERROR("_orange_uci_add_sections: Failed to save changes!\n");
            ret |= -1;
        }
    }

    uci_free_context(context);

    return ret;
}

static int _orange_uci_delete_options(struct uci_package * package, struct uci_section * section,
    const struct orange_blob_field * deleted_options, struct uci_context * context) {

    int ret = 0;

    const struct orange_blob_field * deleted_option = NULL;

    orange_blob_field_for_each_child(deleted_options, deleted_option) {
        if (orange_blob_field_get_type(deleted_option) != BLOB_FIELD_STRING) {
            continue;
        }

        const char * deleted_option_name = orange_blob_field_get_string(deleted_option);
        if (deleted_option_name == NULL || strlen(deleted_option_name) == 0 || deleted_option_name[0] == '.') {
            continue;
        }

        struct uci_ptr ptr = { 0 };
        ptr.p = package;
        ptr.s = section;

        struct uci_element * option_element = NULL;
        struct uci_element * temp_option_element = NULL;

        uci_foreach_element_safe(&section->options, temp_option_element, option_element) {
            struct uci_option * option = uci_to_option(option_element);

            if (option->e.name != NULL && strcmp(option->e.name, deleted_option_name) == 0) {
                ptr.o = option;
                break;
            }
        }

        if (ptr.o == NULL) {
            ERROR("_orange_uci_delete_options: Option %s.%s.%s does not exist!\n", package->e.name, section->e.name, deleted_option_name);
            ret |= -1;
            continue;
        }

        DEBUG("_orange_uci_delete_options: Deleting option: %s.%s.%s\n", package->e.name, section->e.name, deleted_option_name);

        if (uci_delete(context, &ptr) != UCI_OK) {
            ERROR("_orange_uci_delete_options: Failed to delete option: %s.%s.%s!\n", package->e.name, section->e.name, deleted_option_name);
        }
    }

    return ret;
}

static int _orange_uci_delete_sections(const char * config_name, const struct orange_blob_field * deleted_config) {
    struct uci_context * context = uci_alloc_context();
    if (context == NULL) {
        ERROR("l_uci_delete: Failed to allocate uci context!\n");
        return -1;
    }

    struct uci_package * package = NULL;
    const struct uci_ptr package_ptr = { .package = config_name };

    if (uci_load(context, package_ptr.package, &package) != 0) {
        ERROR("_orange_uci_add_options: Failed to load config for package %s!\n", config_name);

        uci_free_context(context);

        return -1;
    }

    int ret = 0;

    const struct orange_blob_field * section_key = NULL;
    const struct orange_blob_field * section_value = NULL;

    orange_blob_field_for_each_kv(deleted_config, section_key, section_value) {
        if (orange_blob_field_get_type(section_key) != BLOB_FIELD_STRING) {
            continue;
        }

        const char * section_name = orange_blob_field_get_string(section_key);
        if (section_name == NULL || strlen(section_name) == 0 || section_name[0] == '.') {
            continue;
        }

        struct uci_section * section = NULL;

        struct uci_element * section_element = NULL;
        struct uci_element * temp_section_element = NULL;

        uci_foreach_element_safe(&package->sections, temp_section_element, section_element) {
            struct uci_section * config_section = uci_to_section(section_element);

            if (config_section->e.name != NULL && strcmp(config_section->e.name, section_name) == 0) {
                section = config_section;
                break;
            }
        }

        if (section == NULL) {
            ERROR("_orange_uci_delete_sections: Section %s.%s does not exist!\n", config_name, section_name);
            ret |= -1;
            continue;
        }

        switch (orange_blob_field_get_type(section_value)) {
            case BLOB_FIELD_ARRAY: {
                ret |= _orange_uci_delete_options(package, section, section_value, context);
                break;
            }
            case BLOB_FIELD_STRING: {
                DEBUG("_orange_uci_delete_sections: Deleting section: %s.%s\n", config_name, section_name);

                struct uci_ptr ptr = { 0 };
                ptr.p = package;
                ptr.s = section;

                if (uci_delete(context, &ptr) != UCI_OK) {
                    ERROR("_orange_uci_delete_sections: Failed to delete section: %s.%s!\n", config_name, section_name);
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
            ERROR("_orange_uci_delete_sections: Failed to save changes!\n");
            ret |= -1;
        }
    }

    uci_free_context(context);

    return ret;
}

static int _orange_uci_get_modified_config(lua_State * L, struct orange_blob * modified_config_blob) {
    if (orange_blob_init(modified_config_blob, NULL, 0) != 0) {
        ERROR("_orange_uci_get_modified_config: Failed to create new blob buffer!\n");
        return -1;
    }

    if (orange_lua_table_to_blob_table(L, modified_config_blob) != 0) {
        ERROR("_orange_uci_get_modified_config: Failed to put modified config in blob buffer!\n");

        orange_blob_free(modified_config_blob);

        return -1;
    }

    return 0;
}

static int l_uci_configs(lua_State * L) {
    struct orange_blob buf = { 0 };

    if (orange_blob_init(&buf, NULL, 0) != 0) {
        ERROR("l_uci_configs: Failed to create new blob buffer!\n");
        lua_pushnil(L);
        return 1;
    }

    if (_orange_uci_configs(&buf) != 0) {
        ERROR("l_uci_configs: Failed to get uci config list!\n");

        orange_blob_free(&buf);

        lua_pushnil(L);
        return 1;
    }

    if (orange_lua_blob_table_to_table(L, orange_blob_field_first_child(orange_blob_head(&buf))) != 0) {
        ERROR("l_uci_configs: Failed to put config list in lua table!\n");
    }

    orange_blob_free(&buf);

    return 1;
}

static int l_uci_get(lua_State * L) {
    const char * config_name = lua_tostring(L, 1);

    if (config_name == NULL) {
        ERROR("l_uci_get: Config name is null!\n");
        lua_pushnil(L);
        return 1;
    }

    struct orange_blob buf = { 0 };
    if (orange_blob_init(&buf, NULL, 0) != 0) {
        ERROR("l_uci_get: Failed to create new blob buffer!\n");
        lua_pushnil(L);
        return 1;
    }

    if (_orange_uci_load_config(config_name, &buf) != 0) {
        ERROR("l_uci_get: Failed to get config for: %s!\n", config_name);

        orange_blob_free(&buf);

        lua_pushnil(L);
        return 1;
    }

    if (orange_lua_blob_table_to_table(L, orange_blob_field_first_child(orange_blob_head(&buf))) != 0) {
        ERROR("l_uci_get: Failed to put config in lua table!\n");
    }

    orange_blob_free(&buf);

    return 1;
}

static int l_uci_set(lua_State * L) {
    const char * config_name = lua_tostring(L, 1);

    if (config_name == NULL) {
        ERROR("l_uci_set: Config name is null!\n");

        lua_pushboolean(L, false);
        return 1;
    }

    struct orange_blob modified_config_blob = { 0 };
    if (_orange_uci_get_modified_config(L, &modified_config_blob) != 0) {
        ERROR("l_uci_set: Failed to get modified config!\n");

        lua_pushboolean(L, false);
        return 1;
    }

    const struct orange_blob_field * modified_config_table = orange_blob_field_first_child(orange_blob_head(&modified_config_blob));
    if (modified_config_table == NULL) {
        ERROR("l_uci_add: Modified config must be passed as a table!\n");

        orange_blob_free(&modified_config_blob);

        lua_pushboolean(L, false);
        return 1;
    }

    if (orange_blob_field_get_type(modified_config_table) != BLOB_FIELD_TABLE) {
        ERROR("l_uci_set: Modified config must be passed as a table!\n");

        lua_pushboolean(L, false);
        return 1;
    }

    if (_orange_uci_modify_sections(config_name, modified_config_table, true, false) != 0) {
        ERROR("l_uci_set: Failed to modify uci config!\n");

        orange_blob_free(&modified_config_blob);

        lua_pushboolean(L, false);
        return 1;
    }

    orange_blob_free(&modified_config_blob);

    lua_pushboolean(L, true);
    return 1;
}

static int l_uci_add(lua_State * L) {
    const char * config_name = lua_tostring(L, 1);
    const bool exist_ok = (bool)(lua_toboolean(L, 2));

    if (config_name == NULL) {
        ERROR("l_uci_add: Config name is null!\n");

        lua_pushboolean(L, false);
        return 1;
    }

    struct orange_blob modified_config_blob = { 0 };
    if (_orange_uci_get_modified_config(L, &modified_config_blob) != 0) {
        ERROR("l_uci_add: Failed to get modified config!\n");

        lua_pushboolean(L, false);
        return 1;
    }

    const struct orange_blob_field * modified_config_table = orange_blob_field_first_child(orange_blob_head(&modified_config_blob));
    if (modified_config_table == NULL) {
        ERROR("l_uci_add: Modified config must be passed as a table!\n");

        orange_blob_free(&modified_config_blob);

        lua_pushboolean(L, false);
        return 1;
    }

    if (orange_blob_field_get_type(modified_config_table) != BLOB_FIELD_TABLE) {
        ERROR("l_uci_add: Modified config must be passed as a table!\n");

        lua_pushboolean(L, false);
        return 1;
    }

    if (_orange_uci_modify_sections(config_name, modified_config_table, exist_ok, true) != 0) {
        ERROR("l_uci_add: Failed to modify uci config!\n");

        orange_blob_free(&modified_config_blob);

        lua_pushboolean(L, false);
        return 1;
    }

    orange_blob_free(&modified_config_blob);

    lua_pushboolean(L, true);
    return 1;
}

static int l_uci_commit(lua_State * L) {
    const char * config_name = lua_tostring(L, 1);
    const bool overwrite = (bool)(lua_toboolean(L, 2));

    if (config_name == NULL) {
        ERROR("l_uci_commit: Config name is null!\n");

        lua_pushboolean(L, false);
        return 1;
    }

    struct uci_context * context = uci_alloc_context();
    if (context == NULL) {
        ERROR("l_uci_commit: Failed to allocate uci context!\n");

        lua_pushboolean(L, false);
        return 1;
    }

    char * config_name_copy = strdup(config_name);
    if (config_name_copy == NULL) {
        ERROR("l_uci_commit: Failed to strdup config name!\n");

        uci_free_context(context);

        lua_pushboolean(L, false);
        return 1;
    }

    struct uci_ptr ptr;
    if (uci_lookup_ptr(context, &ptr, config_name_copy, true) != UCI_OK) {
        ERROR("l_uci_commit: Failed to lookup config: %s!\n", config_name);

        free(config_name_copy);
        uci_free_context(context);

        lua_pushboolean(L, false);
        return 1;
    }

    free(config_name_copy);

    if (uci_commit(context, &ptr.p, overwrite) != UCI_OK) {
        ERROR("l_uci_commit: Failed to commit uci config changes for config: %s!\n", config_name);

        uci_free_context(context);

        lua_pushboolean(L, false);
        return 1;
    }

    uci_free_context(context);

    lua_pushboolean(L, true);
    return 1;
}

static int l_uci_delete(lua_State * L) {
    const char * config_name = lua_tostring(L, 1);

    if (config_name == NULL) {
        ERROR("l_uci_delete: Config name is null!\n");

        lua_pushboolean(L, false);
        return 1;
    }

    struct orange_blob deleted_config_blob = { 0 };

    if (orange_blob_init(&deleted_config_blob, NULL, 0) != 0) {
        ERROR("l_uci_delete: Failed to create new blob buffer!\n");

        lua_pushboolean(L, false);
        return 1;
    }

    if (orange_lua_table_to_blob_table(L, &deleted_config_blob) != 0) {
        ERROR("l_uci_delete: Failed to put deleted config in blob buffer!\n");

        orange_blob_free(&deleted_config_blob);

        lua_pushboolean(L, false);
        return 1;
    }

    const struct orange_blob_field * deleted_config = orange_blob_field_first_child(orange_blob_head(&deleted_config_blob));
    if (deleted_config == NULL) {
        ERROR("l_uci_delete: Deletions must be passed as a table!\n");

        orange_blob_free(&deleted_config_blob);

        lua_pushboolean(L, false);
        return 1;
    }

    if (orange_blob_field_get_type(deleted_config) != BLOB_FIELD_TABLE) {
        ERROR("l_uci_delete: Deletions must be passed as a table!\n");

        orange_blob_free(&deleted_config_blob);

        lua_pushboolean(L, false);
        return 1;
    }


    if (_orange_uci_delete_sections(config_name, deleted_config) != 0) {
        ERROR("l_uci_delete: Failed to modify uci config!\n");

        orange_blob_free(&deleted_config_blob);

        lua_pushboolean(L, false);
        return 1;
    }

    orange_blob_free(&deleted_config_blob);

    lua_pushboolean(L, true);
    return 1;
}

void orange_lua_publish_uci_api(lua_State * L) {
    lua_newtable(L);

    lua_pushstring(L, "configs");
    lua_pushcfunction(L, l_uci_configs);
    lua_settable(L, -3);

    lua_pushstring(L, "get");
    lua_pushcfunction(L, l_uci_get);
    lua_settable(L, -3);

    lua_pushstring(L, "set");
    lua_pushcfunction(L, l_uci_set);
    lua_settable(L, -3);

    lua_pushstring(L, "add");
    lua_pushcfunction(L, l_uci_add);
    lua_settable(L, -3);

    lua_pushstring(L, "commit");
    lua_pushcfunction(L, l_uci_commit);
    lua_settable(L, -3);

    lua_pushstring(L, "delete");
    lua_pushcfunction(L, l_uci_delete);
    lua_settable(L, -3);

    lua_setglobal(L, "UCI");
}