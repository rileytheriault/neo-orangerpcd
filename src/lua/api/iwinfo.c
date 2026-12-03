//
// Created by Riley J. Theriault (she/her) on 12/1/26.
// Email: rileyjtheriault@gmail.com
// Code based off code by Jo-Philipp Wich for rpcd
//

#include "iwinfo.h"

#ifdef ORANGE_WITH_IWINFO

#include <dirent.h>
#include <iwinfo.h>
#include <lauxlib.h>
#include <net/ethernet.h>
#include <netinet/ether.h>

#include "shared/iwinfo.h"

#include "utils/internal.h"
#include "utils/crypto/sha256.h"

static void _iwinfo_get_bit_array(lua_State * L, const char * name, uint32_t bits, const char * const values[],
    const size_t length, const bool to_lowercase, const uint32_t none) {

    if (bits == 0) {
        bits = none;
    }

    lua_pushstring(L, name);
    lua_newtable(L);

    lua_Integer index = 1;

    for (size_t bit = 0; bit < length; ++bit) {
        if (bits & 1 << bit) {
            const char * str = values[bit];

            if (to_lowercase) {
                char buf[128];
                char * dst = buf;

                const size_t str_length = strlen(str);
                if (str_length >= sizeof(buf)) {
                    dst = malloc(str_length + 1);
                    if (dst == NULL) {
                        iwinfo_finish();
                        pthread_mutex_unlock(&g_iwinfo_lock);

                        ERROR("Failed to allocate string buffer!\n");
                        luaL_error(L, "Failed to allocate string buffer!\n");
                    }
                }

                for (size_t i = 0; i < str_length; ++i) {
                    dst[i] = tolower(str[i]);
                }
                dst[str_length] = '\0';

                lua_pushinteger(L, index);
                lua_pushstring(L, dst);
                lua_settable(L, -3);

                if (str_length >= sizeof(buf)) {
                    free(dst);
                }

                index++;
                continue;
            }

            lua_pushinteger(L, index);
            lua_pushstring(L, str);
            lua_settable(L, -3);

            index++;
        }
    }

    lua_settable(L, -3);
}

static void _iwinfo_get_encryption(lua_State * L, const struct iwinfo_crypto_entry * crypto) {
    lua_pushstring(L, "encryption");
    lua_newtable(L);

    lua_pushstring(L, "enabled");
    lua_pushboolean(L, (bool)(crypto->enabled));
    lua_settable(L, -3);

    if (crypto->enabled) {
        if (crypto->wpa_version) {
            lua_pushstring(L, "wpa");
            lua_newtable(L);

            lua_Integer index = 1;
            for (size_t i = 0; i < 3; ++i) {
                if (crypto->wpa_version & (1 << i)) {
                    lua_pushinteger(L, index);
                    lua_pushinteger(L, (lua_Integer)(i + 1));
                    lua_settable(L, -3);
                    index++;
                }
            }

            lua_settable(L, -3);

            _iwinfo_get_bit_array(L, "authentication", crypto->auth_suites, IWINFO_KMGMT_NAMES,
                IWINFO_KMGMT_COUNT, true, IWINFO_KMGMT_NONE);
        } else {
            _iwinfo_get_bit_array(L, "wep", crypto->auth_algs, IWINFO_AUTH_NAMES,
                IWINFO_AUTH_COUNT, true, 0);
        }

        _iwinfo_get_bit_array(L, "ciphers", crypto->pair_ciphers | crypto->group_ciphers, IWINFO_CIPHER_NAMES,
            IWINFO_CIPHER_COUNT, true, IWINFO_CIPHER_NONE);
    }

    lua_settable(L, -3);
}

#define lua_check_push_integer(L, name, val) \
    if (((sizeof(lua_Integer) == sizeof(int64_t) && (val) <= INT64_MAX) || \
        (sizeof(lua_Integer) == sizeof(int32_t) && (val) <= INT32_MAX)) || \
        sizeof(lua_Integer) > sizeof(val)) { \
        lua_pushstring(L, (name)); \
        lua_pushinteger(L, (lua_Integer)(val)); \
        lua_settable(L, -3); \
    }

static void _iwinfo_get_rateinfo(lua_State * L, const struct iwinfo_rate_entry * rate) {
    lua_pushstring(L, "ht");
    lua_pushboolean(L, (bool)(rate->is_ht));
    lua_settable(L, -3);

    lua_pushstring(L, "vht");
    lua_pushboolean(L, (bool)(rate->is_vht));
    lua_settable(L, -3);

    lua_pushstring(L, "he");
    lua_pushboolean(L, (bool)(rate->is_he));
    lua_settable(L, -3);

    lua_pushstring(L, "eht");
    lua_pushboolean(L, (bool)(rate->is_eht));
    lua_settable(L, -3);

    lua_pushstring(L, "mhz");
    lua_pushinteger(L, (lua_Integer)(((uint32_t)(rate->mhz_hi) << 8) ^ (uint32_t)(rate->mhz)));
    lua_settable(L, -3);

    lua_check_push_integer(L, "rate", rate->rate);

    if (rate->is_ht) {
        lua_pushstring(L, "mcs");
        lua_pushinteger(L, (lua_Integer)(rate->mcs));
        lua_settable(L, -3);

        lua_pushstring(L, "40mhz");
        lua_pushboolean(L, (bool)(rate->is_40mhz));
        lua_settable(L, -3);

        lua_pushstring(L, "short_gi");
        lua_pushboolean(L, (bool)(rate->is_short_gi));
        lua_settable(L, -3);
    } else if (rate->is_vht) {
        lua_pushstring(L, "mcs");
        lua_pushinteger(L, (lua_Integer)(rate->mcs));
        lua_settable(L, -3);

        lua_pushstring(L, "nss");
        lua_pushinteger(L, (lua_Integer)(rate->nss));
        lua_settable(L, -3);

        lua_pushstring(L, "short_gi");
        lua_pushboolean(L, (bool)(rate->is_short_gi));
        lua_settable(L, -3);
    } else if (rate->is_he) {
        lua_pushstring(L, "mcs");
        lua_pushinteger(L, (lua_Integer)(rate->mcs));
        lua_settable(L, -3);

        lua_pushstring(L, "nss");
        lua_pushinteger(L, (lua_Integer)(rate->nss));
        lua_settable(L, -3);

        lua_pushstring(L, "he_gi");
        lua_pushinteger(L, (lua_Integer)(rate->he_gi));
        lua_settable(L, -3);

        lua_pushstring(L, "he_dcm");
        lua_pushinteger(L, (lua_Integer)(rate->he_dcm));
        lua_settable(L, -3);
    } else if (rate->is_eht) {
        lua_pushstring(L, "mcs");
        lua_pushinteger(L, (lua_Integer)(rate->mcs));
        lua_settable(L, -3);

        lua_pushstring(L, "nss");
        lua_pushinteger(L, (lua_Integer)(rate->nss));
        lua_settable(L, -3);

        lua_pushstring(L, "eht_gi");
        lua_pushinteger(L, (lua_Integer)(rate->eht_gi));
        lua_settable(L, -3);
    }
}

static int _iwinfo_hw_ht_mode(lua_State * L, const char * ifname, const struct iwinfo_ops * iwinfo, const int hwmodelist) {
    char text[64] = { 0 };
    if (iwinfo_format_hwmodes(hwmodelist, text, sizeof(text)) > 0) {
        lua_pushstring(L, "hwmodes_text");
        lua_pushstring(L, text);
        lua_settable(L, -3);
    }

    if (hwmodelist == IWINFO_80211_AD) {
        lua_pushstring(L, "hwmode");
        lua_pushstring(L, "ad");
        lua_settable(L, -3);
        return 0;
    }

    int htmode = 0;
    if (iwinfo->htmode(ifname, &htmode) != 0) {
        ERROR("Failed to get iwinfo htmode!\n");
        return -1;
    }

    const char * htmode_str = iwinfo_htmode_name(htmode);
    if (htmode_str == NULL) {
        htmode_str = "unknown";
    }

    lua_pushstring(L, "htmode");
    lua_pushstring(L, htmode_str);
    lua_settable(L, -3);

    const char * hwmode_str = NULL;
    if (iwinfo_htmode_is_ht(htmode)) {
        hwmode_str = "n";
    } else if (iwinfo_htmode_is_vht(htmode)) {
        hwmode_str = "ac";
    } else if (iwinfo_htmode_is_he(htmode)) {
        hwmode_str = "ax";
    } else if (iwinfo_htmode_is_eht(htmode)) {
        hwmode_str = "be";
    } else if (hwmodelist & IWINFO_80211_N) {
        hwmode_str = "n";
    } else if (hwmodelist & IWINFO_80211_G) {
        hwmode_str = "g";
    } else if (hwmodelist & IWINFO_80211_B) {
        hwmode_str = "b";
    } else if (hwmodelist & IWINFO_80211_A) {
        hwmode_str = "a";
    } else {
        hwmode_str = "unknown";
    }

    lua_pushstring(L, "hwmode");
    lua_pushstring(L, hwmode_str);
    lua_settable(L, -3);

    return 0;
}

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

    if (lua_checkstack(L, 256) != 1) {
        ERROR("Failed to grow lua stack!\n");
        luaL_error(L, "Failed to grow lua stack!");
    }

    pthread_mutex_lock(&g_iwinfo_lock);

    const struct iwinfo_ops * iwinfo = iwinfo_backend(ifname);
    if (iwinfo == NULL) {
        ERROR("Failed to get iwinfo backend!\n");

        pthread_mutex_unlock(&g_iwinfo_lock);

        lua_pushnil(L);
        return 1;
    }

    lua_newtable(L);

    char buf[IWINFO_BUFSIZE];
    int iwinfo_ret;

#define iwinfo_get_string(name, method) \
    sha256_explicit_bzero(buf, sizeof(buf)); \
    if (method(ifname, buf) == 0) { \
        lua_pushstring(L, name); \
        lua_pushstring(L, buf); \
        lua_settable(L, -3); \
    }

#define iwinfo_get_int(name, method) \
    iwinfo_ret = 0; \
    if (method(ifname, &iwinfo_ret) == 0) { \
        lua_pushstring(L, name); \
        lua_pushinteger(L, (lua_Integer)(iwinfo_ret)); \
        lua_settable(L, -3); \
    }

#define iwinfo_get_mapped_string(name, method, map) \
    iwinfo_ret = -1; \
    if (method(ifname, &iwinfo_ret) == 0 && iwinfo_ret >= 0) { \
        lua_pushstring(L, name); \
        lua_pushstring(L, map[iwinfo_ret]); \
        lua_settable(L, -3); \
    }

    iwinfo_get_string("phy", iwinfo->phyname);
    iwinfo_get_string("ssid", iwinfo->ssid);
    iwinfo_get_string("bssid", iwinfo->bssid);
    iwinfo_get_string("country", iwinfo->country);

    iwinfo_get_int("frequency", iwinfo->frequency);
    iwinfo_get_int("frequency_offset", iwinfo->frequency_offset);

    iwinfo_get_mapped_string("mode", iwinfo->mode, IWINFO_OPMODE_NAMES);
    iwinfo_get_int("channel", iwinfo->channel);
    iwinfo_get_int("center_chan1", iwinfo->center_chan1);
    iwinfo_get_int("center_chan2", iwinfo->center_chan2);

    iwinfo_get_int("txpower", iwinfo->txpower);
    iwinfo_get_int("txpower_offset", iwinfo->txpower_offset);

    iwinfo_get_int("quality", iwinfo->quality);
    iwinfo_get_int("quality_max", iwinfo->quality_max);

    iwinfo_get_int("signal", iwinfo->signal);
    iwinfo_get_int("noise", iwinfo->noise);

    iwinfo_get_int("bitrate", iwinfo->bitrate);

#undef iwinfo_get_string
#undef iwinfo_get_int
#undef iwinfo_get_mapped_string

    struct iwinfo_crypto_entry crypto = { 0 };
    if (iwinfo->encryption(ifname, (char *)(&crypto)) == 0) {
        _iwinfo_get_encryption(L, &crypto);
    }

    int htmodes = 0;
    if (iwinfo->htmodelist(ifname, &htmodes) == 0) {
        _iwinfo_get_bit_array(L, "htmodes", htmodes & ~IWINFO_HTMODE_NOHT, IWINFO_HTMODE_NAMES,
            IWINFO_HTMODE_COUNT, false, 0);
    }

    int hwmodes = 0;
    if (iwinfo->hwmodelist(ifname, &hwmodes) == 0) {
        _iwinfo_get_bit_array(L, "hwmodes", hwmodes, IWINFO_80211_NAMES,
            IWINFO_80211_COUNT, false, 0);

        if (hwmodes) {
            _iwinfo_hw_ht_mode(L, ifname, iwinfo, hwmodes);
        }
    }

    lua_pushstring(L, "hardware");
    lua_newtable(L);

    struct iwinfo_hardware_id hardware_ids = { 0 };
    if (iwinfo->hardware_id(ifname, (char *)(&hardware_ids)) == 0) {
        lua_pushstring(L, "ids");
        lua_newtable(L);

        lua_pushinteger(L, (lua_Integer)(1));
        lua_pushinteger(L, (lua_Integer)(hardware_ids.vendor_id));
        lua_settable(L, -3);

        lua_pushinteger(L, (lua_Integer)(2));
        lua_pushinteger(L, (lua_Integer)(hardware_ids.device_id));
        lua_settable(L, -3);

        lua_pushinteger(L, (lua_Integer)(3));
        lua_pushinteger(L, (lua_Integer)(hardware_ids.subsystem_vendor_id));
        lua_settable(L, -3);

        lua_pushinteger(L, (lua_Integer)(4));
        lua_pushinteger(L, (lua_Integer)(hardware_ids.subsystem_device_id));
        lua_settable(L, -3);

        lua_settable(L, -3);
    }

    lua_settable(L, -3);

    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return 1;
}

static int l_iwinfo_scan(lua_State * L) {
    const char * ifname = luaL_checkstring(L, 1);

    pthread_mutex_lock(&g_iwinfo_lock);

    const struct iwinfo_ops * iwinfo = iwinfo_backend(ifname);
    if (iwinfo == NULL) {
        ERROR("Failed to get iwinfo backend!\n");

        pthread_mutex_unlock(&g_iwinfo_lock);

        lua_pushnil(L);
        return 1;
    }

    char buf[IWINFO_BUFSIZE] = { 0 };
    int len = 0;
    if (iwinfo->scanlist(ifname, buf, &len) != 0 || len < sizeof(struct iwinfo_scanlist_entry) || (size_t)(len) > sizeof(buf)) {
        ERROR("Failed to call scanlist!\n");

        iwinfo_finish();
        pthread_mutex_unlock(&g_iwinfo_lock);

        lua_pushnil(L);
        return 1;
    }

    lua_newtable(L);

    lua_Integer index = 1;
    for (size_t i = 0; i + sizeof(struct iwinfo_scanlist_entry) <= (size_t)(len); i += sizeof(struct iwinfo_scanlist_entry)) {
        const struct iwinfo_scanlist_entry * entry = (const struct iwinfo_scanlist_entry *)(buf + i);

        if (lua_checkstack(L, 256) != 1) {
            iwinfo_finish();
            pthread_mutex_unlock(&g_iwinfo_lock);

            ERROR("Failed to grow lua stack!\n");
            luaL_error(L, "Failed to grow lua stack!");
        }

        lua_pushinteger(L, index);
        lua_newtable(L);

        char bssid[32] = { 0 };
        const int snprintf_ret = snprintf(bssid, sizeof(bssid), "%02x:%02x:%02x:%02x:%02x:%02x",
            entry->mac[0], entry->mac[1], entry->mac[2], entry->mac[3], entry->mac[4], entry->mac[5]);

        if (snprintf_ret > 0 && snprintf_ret < sizeof(bssid)) {
            lua_pushstring(L, "bssid");
            lua_pushstring(L, bssid);
            lua_settable(L, -3);
        }

        lua_pushstring(L, "ssid");
        lua_pushstring(L, entry->ssid);
        lua_settable(L, -3);

        lua_pushstring(L, "mode");
        lua_pushstring(L, IWINFO_OPMODE_NAMES[entry->mode]);
        lua_settable(L, -3);

        const int band = iwinfo_band2ghz(entry->band);
        if (band > 0) {
            lua_pushstring(L, "band");
            lua_pushinteger(L, (lua_Integer)(band));
            lua_settable(L, -3);
        }

        lua_pushstring(L, "channel");
        lua_pushinteger(L, (lua_Integer)(entry->channel));
        lua_settable(L, -3);

        lua_check_push_integer(L, "mhz", entry->mhz);

        lua_pushstring(L, "signal");
        lua_pushinteger(L, (lua_Integer)((int)(entry->signal) - 0x100));
        lua_settable(L, -3);

        lua_pushstring(L, "quality");
        lua_pushinteger(L, (lua_Integer)(entry->quality));
        lua_settable(L, -3);

        lua_pushstring(L, "quality_max");
        lua_pushinteger(L, (lua_Integer)(entry->quality_max));
        lua_settable(L, -3);

        if (entry->ht_chan_info.primary_chan) {
            lua_pushstring(L, "ht_operation");
            lua_newtable(L);

            lua_pushstring(L, "primary_channel");
            lua_pushinteger(L, (lua_Integer)(entry->ht_chan_info.primary_chan));
            lua_settable(L, -3);

            lua_pushstring(L, "secondary_channel_offset");
            lua_pushstring(L, ht_secondary_offset[entry->ht_chan_info.secondary_chan_off]);
            lua_settable(L, -3);

            lua_pushstring(L, "channel_width");
            lua_pushinteger(L, (lua_Integer)(ht_chan_width[entry->ht_chan_info.chan_width]));
            lua_settable(L, -3);

            lua_settable(L, -3);
        }

        if (entry->vht_chan_info.center_chan_1) {
            lua_pushstring(L, "vht_operation");
            lua_newtable(L);

            lua_pushstring(L, "channel_width");
            lua_pushinteger(L, (lua_Integer)(vht_chan_width[entry->vht_chan_info.chan_width]));
            lua_settable(L, -3);

            lua_pushstring(L, "center_freq_1");
            lua_pushinteger(L, (lua_Integer)(entry->vht_chan_info.center_chan_1));
            lua_settable(L, -3);

            lua_pushstring(L, "center_freq_2");
            lua_pushinteger(L, (lua_Integer)(entry->vht_chan_info.center_chan_2));
            lua_settable(L, -3);

            lua_settable(L, -3);
        }

        if (entry->he_chan_info.center_chan_1) {
            lua_pushstring(L, "he_operation");
            lua_newtable(L);

            lua_pushstring(L, "channel_width");
            lua_pushinteger(L, (lua_Integer)(eht_chan_width[entry->he_chan_info.chan_width]));
            lua_settable(L, -3);

            lua_pushstring(L, "center_freq_1");
            lua_pushinteger(L, (lua_Integer)(entry->he_chan_info.center_chan_1));
            lua_settable(L, -3);

            lua_pushstring(L, "center_freq_2");
            lua_pushinteger(L, (lua_Integer)(entry->he_chan_info.center_chan_2));
            lua_settable(L, -3);

            lua_settable(L, -3);
        }

        if (entry->eht_chan_info.center_chan_1) {
            lua_pushstring(L, "eht_operation");
            lua_newtable(L);

            lua_pushstring(L, "channel_width");
            lua_pushinteger(L, (lua_Integer)(eht_chan_width[entry->eht_chan_info.chan_width]));
            lua_settable(L, -3);

            lua_pushstring(L, "center_freq_1");
            lua_pushinteger(L, (lua_Integer)(entry->eht_chan_info.center_chan_1));
            lua_settable(L, -3);

            lua_pushstring(L, "center_freq_2");
            lua_pushinteger(L, (lua_Integer)(entry->eht_chan_info.center_chan_2));
            lua_settable(L, -3);

            lua_settable(L, -3);
        }

        _iwinfo_get_encryption(L, &entry->crypto);

        lua_settable(L, -3);

        index++;
    }

    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return 1;
}

static int l_iwinfo_assoclist(lua_State * L) {
    const char * ifname = luaL_checkstring(L, 1);
    const char * mac = lua_tostring(L, 2);

    pthread_mutex_lock(&g_iwinfo_lock);

    const struct iwinfo_ops * iwinfo = iwinfo_backend(ifname);
    if (iwinfo == NULL) {
        ERROR("Failed to get iwinfo backend!\n");

        pthread_mutex_unlock(&g_iwinfo_lock);

        lua_pushnil(L);
        return 1;
    }

    struct ether_addr mac_ether_addr = { 0 };
    const struct ether_addr * mac_addr = NULL;

    if (mac != NULL) {
        if (ether_aton_r(mac, &mac_ether_addr) != NULL) {
            mac_addr = &mac_ether_addr;
        }
    }

    char buf[IWINFO_BUFSIZE] = { 0 };
    int len = 0;
    if (iwinfo->assoclist(ifname, buf, &len) != 0 || len < sizeof(struct iwinfo_assoclist_entry) || (size_t)(len) > sizeof(buf)) {
        ERROR("Failed to call assoclist!\n");

        iwinfo_finish();
        pthread_mutex_unlock(&g_iwinfo_lock);

        lua_pushnil(L);
        return 1;
    }

    lua_newtable(L);

    lua_Integer index = 1;
    for (size_t i = 0; i + sizeof(struct iwinfo_assoclist_entry) <= (size_t)(len); i += sizeof(struct iwinfo_assoclist_entry)) {
        const struct iwinfo_assoclist_entry * entry = (const struct iwinfo_assoclist_entry *)(buf + i);

        if (mac_addr == NULL) {
            lua_pushinteger(L, index);
            lua_newtable(L);
        } else if (memcmp(mac_addr, entry->mac, ETH_ALEN) != 0) {
            continue;
        }

        if (lua_checkstack(L, 256) != 1) {
            iwinfo_finish();
            pthread_mutex_unlock(&g_iwinfo_lock);

            ERROR("Failed to grow lua stack!\n");
            luaL_error(L, "Failed to grow lua stack!");
        }

        char mac_str[32] = { 0 };
        const int snprintf_ret = snprintf(mac_str, sizeof(mac_str), "%02x:%02x:%02x:%02x:%02x:%02x",
             entry->mac[0], entry->mac[1], entry->mac[2], entry->mac[3], entry->mac[4],entry->mac[5]);

        if (snprintf_ret > 0 && snprintf_ret < sizeof(mac_str)) {
            lua_pushstring(L, "mac");
            lua_pushstring(L, mac_str);
            lua_settable(L, -3);
        }

        lua_pushstring(L, "signal");
        lua_pushinteger(L, (lua_Integer)(entry->signal));
        lua_settable(L, -3);

        lua_pushstring(L, "signal_avg");
        lua_pushinteger(L, (lua_Integer)(entry->signal_avg));
        lua_settable(L, -3);

        lua_pushstring(L, "noise");
        lua_pushinteger(L, (lua_Integer)(entry->noise));
        lua_settable(L, -3);

        lua_check_push_integer(L, "inactive", entry->inactive);

        lua_check_push_integer(L, "connected_time", entry->connected_time);

        lua_check_push_integer(L, "thr", entry->thr);

        lua_pushstring(L, "authorized");
        lua_pushboolean(L, (bool)(entry->is_authorized));
        lua_settable(L, -3);

        lua_pushstring(L, "authenticated");
        lua_pushboolean(L, (bool)(entry->is_authenticated));
        lua_settable(L, -3);

        lua_pushstring(L, "preamble");
        lua_pushstring(L, entry->is_preamble_short ? "short" : "long");
        lua_settable(L, -3);

        lua_pushstring(L, "wme");
        lua_pushboolean(L, (bool)(entry->is_wme));
        lua_settable(L, -3);

        lua_pushstring(L, "mfp");
        lua_pushboolean(L, (bool)(entry->is_mfp));
        lua_settable(L, -3);

        lua_pushstring(L, "tdls");
        lua_pushboolean(L, (bool)(entry->is_tdls));
        lua_settable(L, -3);

        lua_pushstring(L, "llid");
        lua_pushinteger(L, (lua_Integer)(entry->llid));
        lua_settable(L, -3);

        lua_pushstring(L, "plid");
        lua_pushinteger(L, (lua_Integer)(entry->plid));
        lua_settable(L, -3);

        lua_pushstring(L, "plink_state");
        lua_pushstring(L, entry->plink_state);
        lua_settable(L, -3);

        lua_pushstring(L, "local_ps");
        lua_pushstring(L, entry->local_ps);
        lua_settable(L, -3);

        lua_pushstring(L, "peer_ps");
        lua_pushstring(L, entry->peer_ps);
        lua_settable(L, -3);

        lua_pushstring(L, "nonpeer_ps");
        lua_pushstring(L, entry->nonpeer_ps);
        lua_settable(L, -3);

        lua_pushstring(L, "rx");
        lua_newtable(L);

        lua_check_push_integer(L, "drop_misc", entry->rx_drop_misc);

        lua_check_push_integer(L, "bytes", entry->rx_bytes);

        lua_check_push_integer(L, "packets", entry->rx_packets);

        _iwinfo_get_rateinfo(L, &entry->rx_rate);

        lua_settable(L, -3);

        lua_pushstring(L, "tx");
        lua_newtable(L);

        lua_check_push_integer(L, "failed", entry->tx_failed);

        lua_check_push_integer(L, "retries", entry->tx_retries);

        lua_check_push_integer(L, "packets", entry->tx_packets);

        lua_check_push_integer(L, "bytes", entry->tx_bytes);

        _iwinfo_get_rateinfo(L, &entry->tx_rate);

        lua_settable(L, -3);

        if (mac_addr == NULL) {
            lua_settable(L, -3);
        } else {
            iwinfo_finish();
            pthread_mutex_unlock(&g_iwinfo_lock);

            return 1;
        }

        index++;
    }

    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return 1;
}

static int l_iwinfo_freqlist(lua_State * L) {
    const char * ifname = luaL_checkstring(L, 1);

    pthread_mutex_lock(&g_iwinfo_lock);

    const struct iwinfo_ops * iwinfo = iwinfo_backend(ifname);
    if (iwinfo == NULL) {
        ERROR("Failed to get iwinfo backend!\n");

        pthread_mutex_unlock(&g_iwinfo_lock);

        lua_pushnil(L);
        return 1;
    }

    char buf[IWINFO_BUFSIZE] = { 0 };
    int len = 0;
    if (iwinfo->freqlist(ifname, buf, &len) != 0 || len < sizeof(struct iwinfo_freqlist_entry) || (size_t)(len) > sizeof(buf)) {
        ERROR("Failed to call freqlist!\n");

        iwinfo_finish();
        pthread_mutex_unlock(&g_iwinfo_lock);

        lua_pushnil(L);
        return 1;
    }

    int channel = -1;
    if (iwinfo->channel(ifname, &channel) != 0) {
        channel = -1;
    }

    lua_newtable(L);

    lua_Integer index = 1;
    for (size_t i = 0; i + sizeof(struct iwinfo_freqlist_entry) <= (size_t)(len); i += sizeof(struct iwinfo_freqlist_entry)) {
        const struct iwinfo_freqlist_entry * entry = (const struct iwinfo_freqlist_entry *)(buf + i);

        if (lua_checkstack(L, 32) != 1) {
            iwinfo_finish();
            pthread_mutex_unlock(&g_iwinfo_lock);

            ERROR("Failed to grow lua stack!\n");
            luaL_error(L, "Failed to grow lua stack!");
        }

        lua_pushinteger(L, index);
        lua_newtable(L);

        const uint32_t band = iwinfo_band2ghz(entry->band);
        if (band > 0) {
            lua_check_push_integer(L, "band", band);
        }

        lua_pushstring(L, "channel");
        lua_pushinteger(L, (lua_Integer)(entry->channel));
        lua_settable(L, -3);

        lua_check_push_integer(L, "mhz", entry->mhz);

        lua_pushstring(L, "restricted");
        lua_pushboolean(L, (bool)(entry->restricted));
        lua_settable(L, -3);

        _iwinfo_get_bit_array(L, "flags", entry->flags, IWINFO_FREQ_FLAG_NAMES,
            IWINFO_FREQ_FLAG_COUNT, true, 0);

        if (channel >= 0) {
            lua_pushstring(L, "active");
            lua_pushboolean(L, (bool)(entry->channel == channel));
            lua_settable(L, -3);
        }

        lua_settable(L, -3);

        index++;
    }

    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return 1;
}

static int l_iwinfo_txpowerlist(lua_State * L) {
    const char * ifname = luaL_checkstring(L, 1);

    pthread_mutex_lock(&g_iwinfo_lock);

    const struct iwinfo_ops * iwinfo = iwinfo_backend(ifname);
    if (iwinfo == NULL) {
        ERROR("Failed to get iwinfo backend!\n");

        pthread_mutex_unlock(&g_iwinfo_lock);

        lua_pushnil(L);
        return 1;
    }

    char buf[IWINFO_BUFSIZE] = { 0 };
    int len = 0;
    if (iwinfo->txpwrlist(ifname, buf, &len) != 0 || len < sizeof(struct iwinfo_txpwrlist_entry) || (size_t)(len) > sizeof(buf)) {
        ERROR("Failed to call freqlist!\n");

        iwinfo_finish();
        pthread_mutex_unlock(&g_iwinfo_lock);

        lua_pushnil(L);
        return 1;
    }

    int txpower = -1;
    if (iwinfo->txpower(ifname, &txpower) != 0) {
        txpower = -1;
    }

    int txpower_offset = 0;
    if (iwinfo->txpower_offset(ifname, &txpower_offset) != 0) {
        txpower_offset = 0;
    }

    lua_newtable(L);

    lua_Integer index = 1;
    for (size_t i = 0; i + sizeof(struct iwinfo_txpwrlist_entry) <= (size_t)(len); i += sizeof(struct iwinfo_txpwrlist_entry)) {
        const struct iwinfo_txpwrlist_entry * entry = (const struct iwinfo_txpwrlist_entry *)(buf + i);

        if (lua_checkstack(L, 16) != 1) {
            iwinfo_finish();
            pthread_mutex_unlock(&g_iwinfo_lock);

            ERROR("Failed to grow lua stack!\n");
            luaL_error(L, "Failed to grow lua stack!");
        }

        lua_pushinteger(L, index);
        lua_newtable(L);

        lua_pushstring(L, "dbm");
        lua_pushinteger(L, (lua_Integer)((int)(entry->dbm) + txpower_offset));
        lua_settable(L, -3);

        lua_pushstring(L, "mw");
        lua_pushinteger(L, (lua_Integer)(iwinfo_dbm2mw((int)(entry->dbm) + txpower_offset)));
        lua_settable(L, -3);

        if (txpower >= 0) {
            lua_pushstring(L, "active");
            lua_pushboolean(L, (bool)(entry->dbm == txpower));
            lua_settable(L, -3);
        }

        lua_settable(L, -3);

        index++;
    }

    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return 1;
}

static int l_iwinfo_countrylist(lua_State * L) {
    const char * ifname = luaL_checkstring(L, 1);

    pthread_mutex_lock(&g_iwinfo_lock);

    const struct iwinfo_ops * iwinfo = iwinfo_backend(ifname);
    if (iwinfo == NULL) {
        ERROR("Failed to get iwinfo backend!\n");

        pthread_mutex_unlock(&g_iwinfo_lock);

        lua_pushnil(L);
        return 1;
    }

    char buf[IWINFO_BUFSIZE] = { 0 };
    int len = 0;
    if (iwinfo->countrylist(ifname, buf, &len) != 0 || len < sizeof(struct iwinfo_country_entry) || (size_t)(len) > sizeof(buf)) {
        ERROR("Failed to call countrylist!\n");

        iwinfo_finish();
        pthread_mutex_unlock(&g_iwinfo_lock);

        lua_pushnil(L);
        return 1;
    }

    lua_newtable(L);

    char current[IWINFO_BUFSIZE] = { 0 };
    if (iwinfo->country(ifname, current) != 0) {
        current[0] = '\0';
    }

    lua_Integer index = 1;
    for (const struct iwinfo_iso3166_label * label = IWINFO_ISO3166_NAMES; label->iso3166 != 0; ++label) {
        const struct iwinfo_country_entry * country = NULL;
        for (size_t i = 0; i + sizeof(struct iwinfo_country_entry) <= (size_t)(len); i += sizeof(struct iwinfo_country_entry)) {
            const struct iwinfo_country_entry * entry = (const struct iwinfo_country_entry *)(buf + i);

            if (entry->iso3166 == label->iso3166) {
                country = entry;
                break;
            }
        }

        if (country == NULL) {
            continue;
        }

        const size_t country_code_len = strlen(country->ccode);
        if (country_code_len == 0 || country_code_len > 3) {
            continue;
        }

        if (lua_checkstack(L, 16) != 1) {
            iwinfo_finish();
            pthread_mutex_unlock(&g_iwinfo_lock);

            ERROR("Failed to grow lua stack!\n");
            luaL_error(L, "Failed to grow lua stack!");
        }if (lua_checkstack(L, 16) != 1) {
            iwinfo_finish();
            pthread_mutex_unlock(&g_iwinfo_lock);

            ERROR("Failed to grow lua stack!\n");
            luaL_error(L, "Failed to grow lua stack!");
        }

        lua_pushinteger(L, index);
        lua_newtable(L);

        lua_pushstring(L, "code");
        lua_pushstring(L, country->ccode);
        lua_settable(L, -3);

        lua_pushstring(L, "country");
        lua_pushstring(L, label->name);
        lua_settable(L, -3);

        char iso3166[16] = { 0 };
        const int snprintf_ret = snprintf(iso3166, sizeof(iso3166), "%c%c", label->iso3166 >> 8, label->iso3166 & 0xff);
        if (snprintf_ret > 0 && snprintf_ret < sizeof(iso3166)) {
            lua_pushstring(L, "iso3166");
            lua_pushstring(L, iso3166);
            lua_settable(L, -3);
        }

        if (current[0] != '\0') {
            lua_pushstring(L, "active");
            lua_pushboolean(L, (bool)(strncmp(country->ccode, current, 2) == 0));
            lua_settable(L, -3);
        }

        lua_settable(L, -3);

        index++;
    }

    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return 1;
}

static int l_iwinfo_survey(lua_State * L) {
    const char * ifname = luaL_checkstring(L, 1);

    pthread_mutex_lock(&g_iwinfo_lock);

    const struct iwinfo_ops * iwinfo = iwinfo_backend(ifname);
    if (iwinfo == NULL) {
        ERROR("Failed to get iwinfo backend!\n");

        pthread_mutex_unlock(&g_iwinfo_lock);

        lua_pushnil(L);
        return 1;
    }

    char buf[IWINFO_BUFSIZE] = { 0 };
    int len = 0;
    if (iwinfo->survey(ifname, buf, &len) != 0 || len < sizeof(struct iwinfo_survey_entry) || (size_t)(len) > sizeof(buf)) {
        ERROR("Failed to call survey!\n");

        iwinfo_finish();
        pthread_mutex_unlock(&g_iwinfo_lock);

        lua_pushnil(L);
        return 1;
    }

    lua_newtable(L);

    lua_Integer index = 1;
    for (size_t i = 0; i + sizeof(struct iwinfo_survey_entry) <= (size_t)(len); i += sizeof(struct iwinfo_survey_entry)) {
        const struct iwinfo_survey_entry * entry = (const struct iwinfo_survey_entry *)(buf + i);

        if (lua_checkstack(L, 32) != 1) {
            iwinfo_finish();
            pthread_mutex_unlock(&g_iwinfo_lock);

            ERROR("Failed to grow lua stack!\n");
            luaL_error(L, "Failed to grow lua stack!");
        }

        lua_pushinteger(L, index);
        lua_newtable(L);

        lua_check_push_integer(L, "mhz", entry->mhz);

        lua_pushstring(L, "noise");
        lua_pushinteger(L, (lua_Integer)(entry->noise));
        lua_settable(L, -3);

        lua_check_push_integer(L, "active_time", entry->active_time);

        lua_check_push_integer(L, "busy_time", entry->busy_time);

        lua_check_push_integer(L, "busy_time_ext", entry->busy_time_ext);

        lua_check_push_integer(L, "rx_time", entry->rxtime);

        lua_check_push_integer(L, "tx_time", entry->txtime);

        lua_settable(L, -3);

        index++;
    }

    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return 1;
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

            iwinfo_finish();
            pthread_mutex_unlock(&g_iwinfo_lock);

            return 1;
        }
    }

    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    lua_pushnil(L);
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