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

static void _orange_uci_option_to_blob(const struct uci_option * option, struct blob * buf) {
    switch (option->type) {
        case UCI_TYPE_STRING: {
            blob_put_string(buf, option->v.string);
            break;
        }
        case UCI_TYPE_LIST: {
            const blob_offset_t array_offset = blob_open_array(buf);

            const struct uci_element * element = NULL;
            uci_foreach_element(&option->v.list, element) {
                blob_put_string(buf, element->name);
            }

            blob_close_array(buf, array_offset);
            break;
        }
        default: {
            break;
        }
    }
}

static void _orange_uci_section_to_blob(const struct uci_section * section, const char * name, const size_t index, struct blob * buf) {
    blob_put_string(buf, section->e.name);
    const blob_offset_t section_table = blob_open_table(buf);

    blob_put_string(buf, ".anonymous");
    blob_put_bool(buf, section->anonymous);
    blob_put_string(buf, ".type");
    blob_put_string(buf, section->type);
    blob_put_string(buf, ".name");
    blob_put_string(buf, section->e.name);
    blob_put_string(buf, ".index");
    blob_put_int(buf, index);

    struct uci_element * element = NULL;
    uci_foreach_element(&section->options, element){
        const struct uci_option * option = uci_to_option(element);
        blob_put_string(buf, option->e.name);
        _orange_uci_option_to_blob(option, buf);
    }

    blob_close_table(buf, section_table);
}

static void _uci_config_to_blob(const struct uci_package * package, const char * name, struct blob * buf) {
    struct uci_element * element = NULL;
    size_t index = 0;

    const blob_offset_t package_table = blob_open_table(buf);
    blob_put_string(buf, "values");

    const blob_offset_t section_table = blob_open_table(buf);
    uci_foreach_element(&package->sections, element) {
        _orange_uci_section_to_blob(uci_to_section(element), element->name, index, buf);
        index++;
    }

    blob_close_table(buf, section_table);

    blob_close_table(buf, package_table);
}

static int _orange_uci_load_config(const char * config, struct blob * buf) {
    struct uci_package * package = NULL;
    const struct uci_ptr ptr = { .package = config };
    struct uci_context * context = uci_alloc_context();
    if (context == NULL) {
        ERROR("_orange_uci_load_config: Failed to allocate new uci context!\n");
        return -1;
    }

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

static int _orange_uci_configs(struct blob * buf) {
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

    const blob_offset_t result_table = blob_open_table(buf);
    blob_put_string(buf, "configs");

    const blob_offset_t configs_array = blob_open_array(buf);

    for (char ** ptr = configs; *ptr != NULL; ++ptr) {
        blob_put_string(buf, *ptr);
    }

    if (configs != NULL) {
        free(configs);
    }

    blob_close_array(buf, configs_array);
    blob_close_table(buf, result_table);

    uci_free_context(context);

    return 0;
}

static int _orange_uci_set_option(const char * config_name, const char * section_name, const char * option_name,
    const struct blob_field * option, const struct blob_field * modified_option, struct uci_context * context) {

    const uint8_t option_type = blob_field_get_type(option);
    if (option_type != blob_field_get_type(modified_option)) {
        ERROR("_orange_uci_set_option: Modified option type doesn't match config option type!\n");
        return -1;
    }

    char pointer_path[512];

    if (strlen(config_name) + strlen(section_name) + strlen(option_name) + 3 > sizeof(pointer_path)) {
        ERROR("_orange_uci_set_option: Option path too large for buffer!\n");
        return -1;
    }

    const int snprintf_ret = snprintf(pointer_path, sizeof(pointer_path), "%s.%s.%s", config_name, section_name, option_name);
    if (snprintf_ret < 0 || snprintf_ret >= sizeof(pointer_path)) {
        ERROR("_orange_uci_set_option: Option path too large for buffer!\n");
        return -1;
    }

    TRACE("_orange_uci_set_option: Setting option: %s\n", pointer_path);

    switch (option_type) {
        case BLOB_FIELD_STRING: {
            const char * value_string = blob_field_get_string(modified_option);
            if (value_string == NULL) {
                return -1;
            }

            char * pointer_path_copy = strdup(pointer_path);
            if (pointer_path_copy == NULL) {
                ERROR("_orange_uci_set_option: Failed to strdup pointer path!\n");
                return -1;
            }

            struct uci_ptr ptr = { 0 };
            if (uci_lookup_ptr(context, &ptr, pointer_path_copy, true) != UCI_OK) {
                ERROR("_orange_uci_set_option: Failed to lookup uci pointer!\n");

                if (pointer_path_copy != NULL) {
                    free(pointer_path_copy);
                    pointer_path_copy = NULL;
                }

                return -1;
            }

            if (pointer_path_copy != NULL) {
                free(pointer_path_copy);
                pointer_path_copy = NULL;
            }

            ptr.value = value_string;

            if (uci_set(context, &ptr) != UCI_OK) {
                ERROR("_orange_uci_set_option: Failed to set uci config option: %s!\n", pointer_path);
                return -1;
            }

            if (uci_save(context, ptr.p) != UCI_OK) {
                ERROR("_orange_uci_set_option: Failed to save uci config option: %s!\n", pointer_path);
                return -1;
            }

            break;
        }
        case BLOB_FIELD_ARRAY: {
            struct uci_ptr array_ptr = { 0 };

            {
                char * pointer_path_copy = strdup(pointer_path);
                if (pointer_path_copy == NULL) {
                    ERROR("_orange_uci_set_option: Failed to strdup pointer path!\n");
                    return -1;
                }

                if (uci_lookup_ptr(context, &array_ptr, pointer_path_copy, true) != UCI_OK) {
                    ERROR("_orange_uci_set_option: Failed to lookup uci pointer for option!\n");

                    if (pointer_path_copy != NULL) {
                        free(pointer_path_copy);
                        pointer_path_copy = NULL;
                    }

                    return -1;
                }

                if (pointer_path_copy != NULL) {
                    free(pointer_path_copy);
                    pointer_path_copy = NULL;
                }

                if (uci_delete(context, &array_ptr) != UCI_OK) {
                    ERROR("_orange_uci_set_option: Failed to delete old uci list!\n");
                    return -1;
                }
            }

            const struct blob_field * item = NULL;

            blob_field_for_each_child(modified_option, item) {
                const char * item_string = blob_field_get_string(item);

                char * pointer_path_copy = strdup(pointer_path);
                if (pointer_path_copy == NULL) {
                    ERROR("_orange_uci_set_option: Failed to strdup pointer path!\n");
                    return -1;
                }

                struct uci_ptr array_item_ptr = { 0 };
                if (uci_lookup_ptr(context, &array_item_ptr, pointer_path_copy, true) != UCI_OK) {
                    ERROR("_orange_uci_set_option: Failed to lookup uci pointer for option!\n");

                    if (pointer_path_copy != NULL) {
                        free(pointer_path_copy);
                        pointer_path_copy = NULL;
                    }

                    return -1;
                }

                if (pointer_path_copy != NULL) {
                    free(pointer_path_copy);
                    pointer_path_copy = NULL;
                }

                array_item_ptr.value = item_string;

                if (uci_add_list(context, &array_item_ptr) != UCI_OK) {
                    ERROR("_orange_uci_set_option: Failed to add item to option list!\n");
                    return -1;
                }
            }

            if (uci_save(context, array_ptr.p) != UCI_OK) {
                ERROR("_orange_uci_set_option: Failed to save uci config option: %s!\n", pointer_path);
                return -1;
            }

            break;
        }
        default: {
            break;
        }
    }

    return 0;
}

static int _orange_uci_set_options(const char * config_name, const char * section_name, const struct blob_field * section,
    const struct blob_field * modified_section, struct uci_context * context) {

    const struct blob_field * option_key = NULL;
    const struct blob_field * option_value = NULL;

    blob_field_for_each_kv(section, option_key, option_value) {
        if (blob_field_get_type(option_key) != BLOB_FIELD_STRING) {
            continue;
        }

        const char * option_name = blob_field_get_string(option_key);
        if (option_name == NULL || strlen(option_name) == 0 || option_name[0] == '.') {
            continue;
        }

        const struct blob_field * modified_option_key = NULL;
        const struct blob_field * modified_option_value = NULL;

        blob_field_for_each_kv(modified_section, modified_option_key, modified_option_value) {
            if (blob_field_get_type(modified_option_key) != BLOB_FIELD_STRING) {
                continue;
            }

            const char * modified_option_name = blob_field_get_string(modified_option_key);
            if (modified_option_name == NULL || strcmp(option_name, modified_option_name) != 0) {
                continue;
            }

            if (_orange_uci_set_option(config_name, section_name, option_name, option_value, modified_option_value, context) != 0) {
                ERROR("_orange_uci_set_options: Failed to set option %s.%s.%s!\n", config_name, section_name, option_name);
            }
        }
    }

    return 0;
}

static int _orange_uci_set_sections(const char * config_name, const struct blob_field * config, const struct blob_field * modified_config) {
    if (config == NULL || modified_config == NULL) {
        ERROR("_orange_uci_set_sections: Param is null!\n");
        return -1;
    }

    struct uci_context * context = uci_alloc_context();
    if (context == NULL) {
        ERROR("_orange_uci_set_sections: Failed to allocate uci context!\n");
        return -1;
    }

    const struct blob_field * section_key = NULL;
    const struct blob_field * section_value = NULL;

    blob_field_for_each_kv(config, section_key, section_value) {
        if (blob_field_get_type(section_key) != BLOB_FIELD_STRING) {
            continue;
        }

        if (blob_field_get_type(section_value) != BLOB_FIELD_TABLE) {
            continue;
        }

        const char * section_name = blob_field_get_string(section_key);
        if (section_name == NULL || strlen(section_name) == 0 || section_name[0] == '.') {
            continue;
        }

        const struct blob_field * modified_section_key = NULL;
        const struct blob_field * modified_section_value = NULL;

        blob_field_for_each_kv(modified_config, modified_section_key, modified_section_value) {
            if (blob_field_get_type(modified_section_key) != BLOB_FIELD_STRING) {
                continue;
            }

            if (blob_field_get_type(modified_section_value) != BLOB_FIELD_TABLE) {
                continue;
            }

            const char * modified_section_name = blob_field_get_string(modified_section_key);
            if (modified_section_name == NULL || strcmp(section_name, modified_section_name) != 0) {
                continue;
            }

            _orange_uci_set_options(config_name, section_name, section_value, modified_section_value, context);
        }
    }

    return 0;
}

static int l_uci_get(lua_State * L) {
    const char * config = luaL_checkstring(L, 1);

    if (config == NULL) {
        ERROR("l_uci_get: Param is null!\n");
        lua_pushnil(L);
        return 1;
    }

    struct blob buf = { 0 };
    if (blob_init(&buf, NULL, 0) != 0) {
        ERROR("l_uci_get: Failed to create new blob buffer!\n");
        lua_pushnil(L);
        return 1;
    }

    if (_orange_uci_load_config(config, &buf) != 0) {
        ERROR("l_uci_get: Failed to get config for: %s!\n", config);

        blob_free(&buf);

        lua_pushnil(L);
        return 1;
    }

    if (orange_lua_blob_table_to_table(L, blob_field_first_child(blob_head(&buf))) != 0) {
        ERROR("l_uci_get: Failed to put config in lua table!\n");
    }

    blob_free(&buf);

    return 1;
}

static int l_uci_configs(lua_State * L) {
    struct blob buf = { 0 };

    if (blob_init(&buf, NULL, 0) != 0) {
        ERROR("l_uci_get: Failed to create new blob buffer!\n");
        lua_pushnil(L);
        return 1;
    }

    if (_orange_uci_configs(&buf) != 0) {
        ERROR("l_uci_configs: Failed to get uci config list!\n");

        blob_free(&buf);

        lua_pushnil(L);
        return 1;
    }

    if (orange_lua_blob_table_to_table(L, blob_field_first_child(blob_head(&buf))) != 0) {
        ERROR("l_uci_configs: Failed to put config list in lua table!\n");
    }

    blob_free(&buf);

    return 1;
}

static int l_uci_set(lua_State * L) {
    const char * config_name = luaL_checkstring(L, 1);

    struct blob modified_config_blob = { 0 };
    if (blob_init(&modified_config_blob, NULL, 0) != 0) {
        ERROR("l_uci_set: Failed to create new blob buffer!\n");
        lua_pushboolean(L, false);
        return 1;
    }

    if (orange_lua_table_to_blob_table(L, &modified_config_blob) != 0) {
        ERROR("l_uci_set: Failed to put modified config in blob buffer!\n");

        blob_free(&modified_config_blob);

        lua_pushboolean(L, false);
        return 1;
    }

    struct blob config_blob = { 0 };
    if (blob_init(&config_blob, NULL, 0) != 0) {
        ERROR("l_uci_set: Failed to create new blob buffer!\n");

        blob_free(&modified_config_blob);

        lua_pushboolean(L, false);
        return 1;
    }

    if (_orange_uci_load_config(config_name, &config_blob) != 0) {
        ERROR("l_uci_set: Failed to load uci config!\n");

        blob_free(&config_blob);
        blob_free(&modified_config_blob);

        lua_pushboolean(L, false);
        return 1;
    }

    struct blob_policy policy[] = {
        { .name = "values", .type = BLOB_FIELD_TABLE, .value = NULL }
    };

    if (blob_field_parse_table_values(blob_field_first_child(blob_head(&config_blob)), policy, 1) != 0 || policy[0].value == NULL) {
        ERROR("l_uci_set: Config table loaded from uci config is invalid!\n");

        blob_free(&config_blob);
        blob_free(&modified_config_blob);

        lua_pushboolean(L, false);
        return 1;
    }

    const struct blob_field * config_table = policy[0].value;
    policy[0].value = NULL;

    if (blob_field_parse_table_values(blob_field_first_child(blob_head(&modified_config_blob)), policy, 1) != 0 || policy[0].value == NULL) {
        ERROR("l_uci_set: Config table from lua call is invalid!\n");

        blob_free(&config_blob);
        blob_free(&modified_config_blob);

        lua_pushboolean(L, false);
        return 1;
    }

    const struct blob_field * modified_config_table = policy[0].value;

    if (_orange_uci_set_sections(config_name, config_table, modified_config_table) != 0) {
        ERROR("l_uci_set: Failed to modify uci config!\n");

        blob_free(&config_blob);
        blob_free(&modified_config_blob);

        lua_pushboolean(L, false);
        return 1;
    }

    blob_free(&config_blob);
    blob_free(&modified_config_blob);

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


    lua_setglobal(L, "UCI");
}