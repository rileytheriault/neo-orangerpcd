//
// Created by Riley J. Theriault (she/her) on 12/1/26.
// Email: rileyjtheriault@gmail.com
//

#include "iwinfo.h"

#ifdef ORANGE_WITH_IWINFO
#ifdef ORANGE_WITH_LUA_IWINFO_API

#include <dirent.h>
#include <iwinfo.h>
#include <lauxlib.h>

#include "shared/iwinfo.h"

#include "lua/orange_lua.h"
#include "utils/internal.h"

static int l_iwinfo_devices(lua_State * L) {
    pthread_mutex_lock(&g_iwinfo_lock);

    DIR * dir = opendir("/sys/class/net");
    if (dir == NULL) {
        pthread_mutex_unlock(&g_iwinfo_lock);
        ERROR("Failed to open directory /sys/class/net!\n");

        lua_pushnil(L);
        return 1;
    }

    lua_newtable(L);

    lua_Integer index = 1;

    const struct dirent * ent = NULL;
    while ((ent = readdir(dir)) != NULL) {
        if (ent->d_type != DT_LNK) {
            continue;
        }

        if (iwinfo_type(ent->d_name) != NULL) {
            if (lua_checkstack(L, 10) != 1) {
                closedir(dir);

                iwinfo_finish();
                pthread_mutex_unlock(&g_iwinfo_lock);

                ERROR("Failed to grow lua stack!\n");
                luaL_error(L, "Failed to grow lua stack!");
            }

            lua_pushinteger(L, index);
            lua_pushstring(L, ent->d_name);

            lua_settable(L, -3);

            index++;
        }
    }

    closedir(dir);

    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return 1;
}

static int l_iwinfo_info(lua_State * L) {
    const char * ifname = luaL_checkstring(L, 1);

    struct orange_blob blob = { 0 };
    if (orange_blob_init(&blob, 0) != 0) {
        ERROR("Failed to initialize binary blob!\n");
        luaL_error(L, "Failed to initialize binary blob!");
    }

    const int ret = orange_iwinfo_info(ifname, &blob);
    if (ret < 0) {
        goto error;
    }

    if (ret > 0) {
        orange_blob_free(&blob);
        lua_pushnil(L);
        return 1;
    }

    const struct orange_blob_field * head = orange_blob_head(&blob);
    const struct orange_blob_field * res_key = orange_blob_field_first_child(head);
    if (res_key == NULL) {
        goto error;
    }
    const struct orange_blob_field * res_table = orange_blob_field_next_child(head, res_key);
    if (res_table == NULL) {
        goto error;
    }

    if (orange_lua_blob_table_to_table(L, res_table) != 0) {
        goto error;
    }

    orange_blob_free(&blob);
    return 1;

error:
    orange_blob_free(&blob);
    lua_error(L);
    return -1;
}

static int l_iwinfo_scan(lua_State * L) {
    const char * ifname = luaL_checkstring(L, 1);

    struct orange_blob blob = { 0 };
    if (orange_blob_init(&blob, 0) != 0) {
        ERROR("Failed to initialize binary blob!\n");
        luaL_error(L, "Failed to initialize binary blob!");
    }

    const int ret = orange_iwinfo_scan(ifname, &blob);
    if (ret < 0) {
        goto error;
    }

    if (ret > 0) {
        orange_blob_free(&blob);
        lua_pushnil(L);
        return 1;
    }

    const struct orange_blob_field * head = orange_blob_head(&blob);
    const struct orange_blob_field * res_key = orange_blob_field_first_child(head);
    if (res_key == NULL) {
        goto error;
    }
    const struct orange_blob_field * res_table = orange_blob_field_next_child(head, res_key);
    if (res_table == NULL) {
        goto error;
    }

    if (orange_lua_blob_table_to_table(L, res_table) != 0) {
        goto error;
    }

    orange_blob_free(&blob);
    return 1;

error:
    orange_blob_free(&blob);
    lua_error(L);
    return -1;
}

static int l_iwinfo_assoclist(lua_State * L) {
    const char * ifname = luaL_checkstring(L, 1);
    const char * mac = lua_tostring(L, 2);

    struct orange_blob blob = { 0 };
    if (orange_blob_init(&blob, 0) != 0) {
        ERROR("Failed to initialize binary blob!\n");
        luaL_error(L, "Failed to initialize binary blob!");
    }

    const int ret = orange_iwinfo_assoclist(ifname, mac, &blob);
    if (ret < 0) {
        goto error;
    }

    if (ret > 0) {
        orange_blob_free(&blob);
        lua_pushnil(L);
        return 1;
    }

    const struct orange_blob_field * head = orange_blob_head(&blob);
    const struct orange_blob_field * res_key = orange_blob_field_first_child(head);
    if (res_key == NULL) {
        goto error;
    }
    const struct orange_blob_field * res_table = orange_blob_field_next_child(head, res_key);
    if (res_table == NULL) {
        goto error;
    }

    if (orange_lua_blob_table_to_table(L, res_table) != 0) {
        goto error;
    }

    orange_blob_free(&blob);
    return 1;

error:
    orange_blob_free(&blob);
    lua_error(L);
    return -1;
}

static int l_iwinfo_freqlist(lua_State * L) {
    const char * ifname = luaL_checkstring(L, 1);

    struct orange_blob blob = { 0 };
    if (orange_blob_init(&blob, 0) != 0) {
        ERROR("Failed to initialize binary blob!\n");
        luaL_error(L, "Failed to initialize binary blob!");
    }

    const int ret = orange_iwinfo_freqlist(ifname, &blob);
    if (ret < 0) {
        goto error;
    }

    if (ret > 0) {
        orange_blob_free(&blob);
        lua_pushnil(L);
        return 1;
    }

    const struct orange_blob_field * head = orange_blob_head(&blob);
    const struct orange_blob_field * res_key = orange_blob_field_first_child(head);
    if (res_key == NULL) {
        goto error;
    }
    const struct orange_blob_field * res_table = orange_blob_field_next_child(head, res_key);
    if (res_table == NULL) {
        goto error;
    }

    if (orange_lua_blob_table_to_table(L, res_table) != 0) {
        goto error;
    }

    orange_blob_free(&blob);
    return 1;

error:
    orange_blob_free(&blob);
    lua_error(L);
    return -1;
}

static int l_iwinfo_txpowerlist(lua_State * L) {
    const char * ifname = luaL_checkstring(L, 1);

    struct orange_blob blob = { 0 };
    if (orange_blob_init(&blob, 0) != 0) {
        ERROR("Failed to initialize binary blob!\n");
        luaL_error(L, "Failed to initialize binary blob!");
    }

    const int ret = orange_iwinfo_txpowerlist(ifname, &blob);
    if (ret < 0) {
        goto error;
    }

    if (ret > 0) {
        orange_blob_free(&blob);
        lua_pushnil(L);
        return 1;
    }

    const struct orange_blob_field * head = orange_blob_head(&blob);
    const struct orange_blob_field * res_key = orange_blob_field_first_child(head);
    if (res_key == NULL) {
        goto error;
    }
    const struct orange_blob_field * res_table = orange_blob_field_next_child(head, res_key);
    if (res_table == NULL) {
        goto error;
    }

    if (orange_lua_blob_table_to_table(L, res_table) != 0) {
        goto error;
    }

    orange_blob_free(&blob);
    return 1;

error:
    orange_blob_free(&blob);
    lua_error(L);
    return -1;
}

static int l_iwinfo_countrylist(lua_State * L) {
    const char * ifname = luaL_checkstring(L, 1);

    struct orange_blob blob = { 0 };
    if (orange_blob_init(&blob, 0) != 0) {
        ERROR("Failed to initialize binary blob!\n");
        luaL_error(L, "Failed to initialize binary blob!");
    }

    const int ret = orange_iwinfo_countrylist(ifname, &blob);
    if (ret < 0) {
        goto error;
    }

    if (ret > 0) {
        orange_blob_free(&blob);
        lua_pushnil(L);
        return 1;
    }

    const struct orange_blob_field * head = orange_blob_head(&blob);
    const struct orange_blob_field * res_key = orange_blob_field_first_child(head);
    if (res_key == NULL) {
        goto error;
    }
    const struct orange_blob_field * res_table = orange_blob_field_next_child(head, res_key);
    if (res_table == NULL) {
        goto error;
    }

    if (orange_lua_blob_table_to_table(L, res_table) != 0) {
        goto error;
    }

    orange_blob_free(&blob);
    return 1;

error:
    orange_blob_free(&blob);
    lua_error(L);
    return -1;
}

static int l_iwinfo_survey(lua_State * L) {
    const char * ifname = luaL_checkstring(L, 1);

    struct orange_blob blob = { 0 };
    if (orange_blob_init(&blob, 0) != 0) {
        ERROR("Failed to initialize binary blob!\n");
        luaL_error(L, "Failed to initialize binary blob!");
    }

    const int ret = orange_iwinfo_survey(ifname, &blob);
    if (ret < 0) {
        goto error;
    }

    if (ret > 0) {
        orange_blob_free(&blob);
        lua_pushnil(L);
        return 1;
    }

    const struct orange_blob_field * head = orange_blob_head(&blob);
    const struct orange_blob_field * res_key = orange_blob_field_first_child(head);
    if (res_key == NULL) {
        goto error;
    }
    const struct orange_blob_field * res_table = orange_blob_field_next_child(head, res_key);
    if (res_table == NULL) {
        goto error;
    }

    if (orange_lua_blob_table_to_table(L, res_table) != 0) {
        goto error;
    }

    orange_blob_free(&blob);
    return 1;

error:
    orange_blob_free(&blob);
    lua_error(L);
    return -1;
}

static int l_iwinfo_phyname(lua_State * L) {
    const char * section = luaL_checkstring(L, 1);

    pthread_mutex_lock(&g_iwinfo_lock);

    const char * const backends[] = {
        "nl80211",
        "madwifi",
        "wl"
    };

    for (size_t i = 0; i < ARRAY_SIZE(backends); ++i) {
        const struct iwinfo_ops * iwinfo = iwinfo_backend_by_name(section);
        if (iwinfo == NULL || iwinfo->lookup_phy == NULL) {
            continue;
        }

        char buf[IWINFO_BUFSIZE] = { 0 };
        if (iwinfo->lookup_phy(section, buf) == 0) {
            lua_pushstring(L, buf);
            goto end;
        }
    }

    lua_pushnil(L);

end:
    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return 1;
}

void orange_lua_publish_iwinfo_api(lua_State * L) {
    lua_newtable(L);

    lua_pushstring(L, "devices");
    lua_pushcfunction(L, l_iwinfo_devices);
    lua_settable(L, -3);

    lua_pushstring(L, "info");
    lua_pushcfunction(L, l_iwinfo_info);
    lua_settable(L, -3);

    lua_pushstring(L, "scan");
    lua_pushcfunction(L, l_iwinfo_scan);
    lua_settable(L, -3);

    lua_pushstring(L, "assoclist");
    lua_pushcfunction(L, l_iwinfo_assoclist);
    lua_settable(L, -3);

    lua_pushstring(L, "freqlist");
    lua_pushcfunction(L, l_iwinfo_freqlist);
    lua_settable(L, -3);

    lua_pushstring(L, "txpowerlist");
    lua_pushcfunction(L, l_iwinfo_txpowerlist);
    lua_settable(L, -3);

    lua_pushstring(L, "countrylist");
    lua_pushcfunction(L, l_iwinfo_countrylist);
    lua_settable(L, -3);

    lua_pushstring(L, "survey");
    lua_pushcfunction(L, l_iwinfo_survey);
    lua_settable(L, -3);

    lua_pushstring(L, "phyname");
    lua_pushcfunction(L, l_iwinfo_phyname);
    lua_settable(L, -3);

    lua_setglobal(L, "IWINFO");
}

#endif
#endif