//
// Created by Riley J. Theriault (she/her) on 12/2/26.
// Email: rileyjtheriault@gmail.com
//

#include "iwinfo.h"

#ifdef ORANGE_WITH_IWINFO
#ifdef ORANGE_WITH_IWINFO_RPC_IMPL

#include <pthread.h>
#include <iwinfo.h>
#include <dirent.h>
#include <netinet/ether.h>

#include "shared/iwinfo.h"

#include "rpc/impl/orange_rpc_impl.h"

#include "utils/crypto/sha256.h"

static int _iwinfo_get_bit_array(struct orange_blob * blob, const char * name, uint32_t bits, const char * const values[],
                                 const size_t length, const bool to_lowercase, const uint32_t none) {
    if (bits == 0) {
        bits = none;
    }

    const orange_blob_offset_t array = orange_blob_check_open_array(blob, name, array, error);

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
                        ERROR("Failed to allocate string buffer!\n");
                        goto error;
                    }
                }

                for (size_t i = 0; i < str_length; ++i) {
                    dst[i] = tolower(str[i]);
                }
                dst[str_length] = '\0';

                if (orange_blob_put_string(blob, dst) == NULL) {
                    goto error;
                }

                if (str_length >= sizeof(buf)) {
                    free(dst);
                }

                continue;
            }

            if (orange_blob_put_string(blob, str) == NULL) {
                goto error;
            }
        }
    }

    orange_blob_close_array(blob, array);

    return 0;

error:
    return -1;
}

static int _iwinfo_get_encryption(struct orange_blob * blob, const struct iwinfo_crypto_entry * crypto) {
    const orange_blob_offset_t table = orange_blob_check_open_table(blob, "encryption", table, error);

    orange_blob_check_put_bool(blob, "enabled", crypto->enabled, error);

    if (crypto->enabled) {
        if (crypto->wpa_version) {
            const orange_blob_offset_t wpa_array = orange_blob_check_open_array(blob, "wpa", wpa_array, error);

            for (size_t i = 0; i < 3; ++i) {
                if (crypto->wpa_version & (1 << i)) {
                    if (orange_blob_put_u8(blob, i + 1) == NULL) {
                        goto error;
                    }
                }
            }

            orange_blob_close_array(blob, wpa_array);

            if (_iwinfo_get_bit_array(blob, "authentication", crypto->auth_suites, IWINFO_KMGMT_NAMES,
                IWINFO_KMGMT_COUNT, true, IWINFO_KMGMT_NONE) != 0) {
                goto error;
            }
        } else {
            if (_iwinfo_get_bit_array(blob, "wep", crypto->auth_algs, IWINFO_AUTH_NAMES,
                IWINFO_AUTH_COUNT, true, 0) != 0) {
                goto error;
            }
        }

        if (_iwinfo_get_bit_array(blob, "ciphers", crypto->pair_ciphers | crypto->group_ciphers, IWINFO_CIPHER_NAMES,
            IWINFO_CIPHER_COUNT, true, IWINFO_CIPHER_NONE) != 0) {
            goto error;
        }
    }

error:
    return -1;
}

static int _iwinfo_hw_ht_mode(struct orange_blob * blob, const char * ifname, const struct iwinfo_ops * iwinfo, const int hwmodelist) {
    char text[64] = { 0 };
    if (iwinfo_format_hwmodes(hwmodelist, text, sizeof(text)) > 0) {
        orange_blob_check_put_string(blob, "hwmodes_text", text, error);
    }

    if (hwmodelist == IWINFO_80211_AD) {
        orange_blob_check_put_string(blob, "hwmode", "ad", error);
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

    orange_blob_check_put_string(blob, "htmode", htmode_str, error);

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

    orange_blob_check_put_string(blob, "hwmode", hwmode_str, error);

    return 0;

error:
    return -1;
}

static int _iwinfo_get_rateinfo(struct orange_blob * blob, const struct iwinfo_rate_entry * rate) {
    orange_blob_check_put_bool(blob, "ht", rate->is_ht, error);
    orange_blob_check_put_bool(blob, "vht", rate->is_vht, error);
    orange_blob_check_put_bool(blob, "he", rate->is_he, error);
    orange_blob_check_put_bool(blob, "eht", rate->is_eht, error);
    orange_blob_check_put_u16(blob, "mhz", ((uint16_t)(rate->mhz_hi) << 8) ^ (uint16_t)(rate->mhz), error);
    orange_blob_check_put_u32(blob, "rate", rate->rate, error);

    if (rate->is_ht) {
        orange_blob_check_put_i8(blob, "mcs", rate->mcs, error);
        orange_blob_check_put_bool(blob, "40mhz", rate->is_40mhz, error);
        orange_blob_check_put_bool(blob, "short_gi", rate->is_short_gi, error);
    } else if (rate->is_vht) {
        orange_blob_check_put_u8(blob, "mcs", rate->mcs, error);
        orange_blob_check_put_u8(blob, "nss", rate->nss, error);
        orange_blob_check_put_bool(blob, "short_gi", rate->is_short_gi, error);
    } else if (rate->is_he) {
        orange_blob_check_put_i8(blob, "mcs", rate->mcs, error);
        orange_blob_check_put_u8(blob, "nss", rate->nss, error);
        orange_blob_check_put_u8(blob, "he_gi", rate->he_gi, error);
        orange_blob_check_put_u8(blob, "he_dcm", rate->he_dcm, error);
    } else if (rate->is_eht) {
        orange_blob_check_put_u8(blob, "mcs", rate->mcs, error);
        orange_blob_check_put_u8(blob, "nss", rate->nss, error);
        orange_blob_check_put_u8(blob, "eht_gi", rate->eht_gi, error);
    }

    return 0;
error:
    return -1;
}

static int r_iwinfo_devices(const struct orange_rpc_id * id, const struct orange_session * session,
                            const struct orange_blob_field * args, struct orange_blob * blob) {
    pthread_mutex_lock(&g_iwinfo_lock);

    DIR * dir = opendir("/sys/class/net");
    if (dir == NULL) {
        pthread_mutex_unlock(&g_iwinfo_lock);
        ERROR("Failed to open directory /sys/class/net!\n");

        orange_blob_add_jsonrpc_error(blob, -1, "Failed to open directory /sys/class/net!");
        return 1;
    }

    const orange_blob_offset_t result_table = orange_blob_check_open_table(blob, "result", result_table, error);

    const orange_blob_offset_t array = orange_blob_check_open_array(blob, "results", array, error);

    const struct dirent * ent = NULL;
    while ((ent = readdir(dir)) != NULL) {
        if (ent->d_type != DT_LNK) {
            continue;
        }

        if (iwinfo_type(ent->d_name) != NULL) {
            if (orange_blob_put_string(blob, ent->d_name) == NULL) {
                goto error;
            }
        }
    }

    closedir(dir);

    orange_blob_close_array(blob, array);

    orange_blob_close_table(blob, result_table);

    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return 0;

error:
    closedir(dir);

    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return -1;
}

static int r_iwinfo_info(const struct orange_rpc_id * id, const struct orange_session * session,
                         const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "ifname", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }
    };

    if (orange_blob_field_parse_table_values(args, policy, 1) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

    const char * ifname = orange_blob_field_get_string(policy[0].value);

    pthread_mutex_lock(&g_iwinfo_lock);

    const struct iwinfo_ops * iwinfo = iwinfo_backend(ifname);
    if (iwinfo == NULL) {
        ERROR("Failed to get iwinfo backend!\n");
        orange_blob_add_jsonrpc_error(blob, -1, "Failed to get iwinfo backend!");
        return 1;
    }

    const orange_blob_offset_t result_table = orange_blob_check_open_table(blob, "result", result_table, error);

    char buf[IWINFO_BUFSIZE];
    int iwinfo_ret;

#define iwinfo_get_string(name, method) \
    sha256_explicit_bzero(buf, sizeof(buf)); \
    if (method(ifname, buf) == 0) { \
        orange_blob_check_put_string(blob, name, buf, error); \
    }

#define iwinfo_get_int(name, method) \
    iwinfo_ret = 0; \
    if (method(ifname, &iwinfo_ret) == 0) { \
        orange_blob_check_put_int(blob, name, iwinfo_ret, error); \
    }

#define iwinfo_get_mapped_string(name, method, map) \
    iwinfo_ret = -1; \
    if (method(ifname, &iwinfo_ret) == 0 && iwinfo_ret >= 0) { \
        orange_blob_check_put_string(blob, name, map[iwinfo_ret], error); \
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
        if (_iwinfo_get_encryption(blob, &crypto) != 0) {
            goto error;
        }
    }

    int htmodes = 0;
    if (iwinfo->htmodelist(ifname, &htmodes) == 0) {
        if (_iwinfo_get_bit_array(blob, "htmodes", htmodes & ~IWINFO_HTMODE_NOHT, IWINFO_HTMODE_NAMES,
            IWINFO_HTMODE_COUNT, false, 0) != 0) {
            goto error;
        }
    }

    int hwmodes = 0;
    if (iwinfo->hwmodelist(ifname, &hwmodes) == 0) {
        if (_iwinfo_get_bit_array(blob, "hwmodes", hwmodes, IWINFO_80211_NAMES,
            IWINFO_80211_COUNT, false, 0) != 0) {
            goto error;
        }

        if (hwmodes) {
            if (_iwinfo_hw_ht_mode(blob, ifname, iwinfo, hwmodes) != 0) {
                goto error;
            }
        }
    }

    const orange_blob_offset_t hardware_table = orange_blob_check_open_table(blob, "hardware", hardware_table, error);
    struct iwinfo_hardware_id hardware_ids = { 0 };
    if (iwinfo->hardware_id(ifname, (char *)(&hardware_ids)) == 0) {
        const orange_blob_offset_t ids_array = orange_blob_check_open_array(blob, "ids", ids_array, error);

        if (orange_blob_put_u16(blob, hardware_ids.vendor_id) == NULL ||
            orange_blob_put_u16(blob, hardware_ids.device_id) == NULL ||
            orange_blob_put_u16(blob, hardware_ids.subsystem_vendor_id) == NULL ||
            orange_blob_put_u16(blob, hardware_ids.subsystem_device_id) == NULL) {
            goto error;
        }

        orange_blob_close_array(blob, ids_array);
    }
    orange_blob_close_table(blob, hardware_table);

    orange_blob_close_table(blob, result_table);

    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return 0;

error:
    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return -1;
}

static int r_iwinfo_scan(const struct orange_rpc_id * id, const struct orange_session * session,
                         const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "ifname", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }
    };

    if (orange_blob_field_parse_table_values(args, policy, 1) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

    const char * ifname = orange_blob_field_get_string(policy[0].value);

    pthread_mutex_lock(&g_iwinfo_lock);

    const struct iwinfo_ops * iwinfo = iwinfo_backend(ifname);
    if (iwinfo == NULL) {
        ERROR("Failed to get iwinfo backend!\n");
        orange_blob_add_jsonrpc_error(blob, -1, "Failed to get iwinfo backend!");
        return 1;
    }

    char buf[IWINFO_BUFSIZE] = { 0 };
    int len = 0;
    if (iwinfo->scanlist(ifname, buf, &len) != 0 || (size_t)(len) > sizeof(buf)) {
        ERROR("Failed to call scanlist!\n");

        iwinfo_finish();
        pthread_mutex_unlock(&g_iwinfo_lock);

        orange_blob_add_jsonrpc_error(blob, -1, "Failed to call scanlist!");
        return 1;
    }

    const orange_blob_offset_t result_table = orange_blob_check_open_table(blob, "result", result_table, error);

    const orange_blob_offset_t array = orange_blob_check_open_array(blob, "results", array, error);

    for (size_t i = 0; i + sizeof(struct iwinfo_scanlist_entry) <= (size_t)(len); i += sizeof(struct iwinfo_scanlist_entry)) {
        const struct iwinfo_scanlist_entry * entry = (const struct iwinfo_scanlist_entry *)(buf + i);

        const orange_blob_offset_t table_entry = orange_blob_open_table(blob);
        if (table_entry == ORANGE_BLOB_INVALID_OFFSET) {
            goto error;
        }

        char bssid[32] = { 0 };
        const int snprintf_ret = snprintf(bssid, sizeof(bssid), "%02x:%02x:%02x:%02x:%02x:%02x",
            entry->mac[0], entry->mac[1], entry->mac[2], entry->mac[3], entry->mac[4], entry->mac[5]);

        if (snprintf_ret > 0 && snprintf_ret < sizeof(bssid)) {
            orange_blob_check_put_string(blob, "bssid", bssid, error);
        }

        orange_blob_check_put_string(blob, "ssid", entry->ssid, error);
        orange_blob_check_put_string(blob, "moode", IWINFO_OPMODE_NAMES[entry->mode], error);
        orange_blob_check_put_u32(blob, "band", iwinfo_band2ghz(entry->band), error);
        orange_blob_check_put_u8(blob, "channel", entry->channel, error);
        orange_blob_check_put_u32(blob, "mhz", entry->mhz, error);
        orange_blob_check_put_i16(blob, "signal", (int16_t)(entry->signal) - 0x100, error);
        orange_blob_check_put_u8(blob, "quality", entry->quality, error);
        orange_blob_check_put_u8(blob, "quality_max", entry->quality_max, error);

        if (entry->ht_chan_info.primary_chan) {
            const orange_blob_offset_t op_table = orange_blob_check_open_table(blob, "ht_operation", op_table, error);

            orange_blob_check_put_u8(blob, "primary_channel", entry->ht_chan_info.primary_chan, error);
            orange_blob_check_put_string(blob, "secondary_channel_offset", ht_secondary_offset[entry->ht_chan_info.secondary_chan_off], error);
            orange_blob_check_put_u16(blob, "channel_width", ht_chan_width[entry->ht_chan_info.chan_width], error);

            orange_blob_close_table(blob, op_table);
        }

        if (entry->vht_chan_info.center_chan_1) {
            const orange_blob_offset_t op_table = orange_blob_check_open_table(blob, "vht_operation", op_table, error);

            orange_blob_check_put_u16(blob, "channel_width", vht_chan_width[entry->vht_chan_info.chan_width], error);
            orange_blob_check_put_u8(blob, "center_freq_1", entry->vht_chan_info.center_chan_1, error);
            orange_blob_check_put_u8(blob, "center_freq_2", entry->vht_chan_info.center_chan_2, error);

            orange_blob_close_table(blob, op_table);
        }

        if (entry->he_chan_info.center_chan_1) {
            const orange_blob_offset_t op_table = orange_blob_check_open_table(blob, "he_operation", op_table, error);

            orange_blob_check_put_u16(blob, "channel_width", eht_chan_width[entry->he_chan_info.chan_width], error);
            orange_blob_check_put_u8(blob, "center_freq_1", entry->he_chan_info.center_chan_1, error);
            orange_blob_check_put_u8(blob, "center_freq_2", entry->he_chan_info.center_chan_2, error);

            orange_blob_close_table(blob, op_table);
        }

        if (entry->eht_chan_info.center_chan_1) {
            const orange_blob_offset_t op_table = orange_blob_check_open_table(blob, "eht_operation", op_table, error);

            orange_blob_check_put_u16(blob, "channel_width", eht_chan_width[entry->eht_chan_info.chan_width], error);
            orange_blob_check_put_u8(blob, "center_freq_1", entry->eht_chan_info.center_chan_1, error);
            orange_blob_check_put_u8(blob, "center_freq_2", entry->eht_chan_info.center_chan_2, error);

            orange_blob_close_table(blob, op_table);
        }

        if (_iwinfo_get_encryption(blob, &entry->crypto) != 0) {
            goto error;
        }

        orange_blob_close_table(blob, table_entry);
    }

    orange_blob_close_array(blob, array);
    orange_blob_close_table(blob, result_table);

    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return 0;

error:
    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return -1;
}

static int r_iwinfo_assoclist(const struct orange_rpc_id * id, const struct orange_session * session,
                              const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "ifname", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true },
        { .name = "mac", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = false }
    };

    if (orange_blob_field_parse_table_values(args, policy, 2) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

    const char * ifname = orange_blob_field_get_string(policy[0].value);
    const char * mac = policy[1].value != NULL ? orange_blob_field_get_string(policy[1].value) : NULL;

    pthread_mutex_lock(&g_iwinfo_lock);

    const struct iwinfo_ops * iwinfo = iwinfo_backend(ifname);
    if (iwinfo == NULL) {
        ERROR("Failed to get iwinfo backend!\n");
        orange_blob_add_jsonrpc_error(blob, -1, "Failed to get iwinfo backend!");
        return 1;
    }

    char buf[IWINFO_BUFSIZE] = { 0 };
    int len = 0;
    if (iwinfo->assoclist(ifname, buf, &len) != 0 || (size_t)(len) > sizeof(buf)) {
        ERROR("Failed to call assoclist!\n");

        iwinfo_finish();
        pthread_mutex_unlock(&g_iwinfo_lock);

        orange_blob_add_jsonrpc_error(blob, -1, "Failed to call assoclist!");
        return 1;
    }

    struct ether_addr mac_ether_addr = { 0 };
    const struct ether_addr * mac_addr = NULL;

    if (mac != NULL) {
        if (ether_aton_r(mac, &mac_ether_addr) != NULL) {
            mac_addr = &mac_ether_addr;
        }
    }

    const orange_blob_offset_t result_table = orange_blob_check_open_table(blob, "result", result_table, error);

    orange_blob_offset_t array = ORANGE_BLOB_INVALID_OFFSET;
    if (mac_addr == NULL) {
        array = orange_blob_check_open_array(blob, "results", array, error);
    }

    for (size_t i = 0; i + sizeof(struct iwinfo_assoclist_entry) <= (size_t)(len); i += sizeof(struct iwinfo_assoclist_entry)) {
        const struct iwinfo_assoclist_entry * entry = (const struct iwinfo_assoclist_entry *)(buf + i);

        orange_blob_offset_t table_entry = ORANGE_BLOB_INVALID_OFFSET;
        if (mac_addr == NULL) {
            table_entry = orange_blob_open_table(blob);
            if (table_entry == ORANGE_BLOB_INVALID_OFFSET) {
                goto error;
            }
        } else if (memcmp(mac_addr, entry->mac, ETH_ALEN) != 0) {
            continue;
        }

        char mac_str[32] = { 0 };
        const int snprintf_ret = snprintf(mac_str, sizeof(mac_str), "%02x:%02x:%02x:%02x:%02x:%02x",
             entry->mac[0], entry->mac[1], entry->mac[2], entry->mac[3], entry->mac[4],entry->mac[5]);

        if (snprintf_ret > 0 && snprintf_ret < sizeof(mac_str)) {
            orange_blob_check_put_string(blob, "mac", mac_str, error);
        } else {
            orange_blob_check_put_null(blob, "mac", error);
        }

        orange_blob_check_put_u8(blob, "signal", entry->signal, error);
        orange_blob_check_put_u8(blob, "signal_avg", entry->signal_avg, error);
        orange_blob_check_put_i8(blob, "noise", entry->noise, error)
        orange_blob_check_put_u32(blob, "inactive", entry->inactive, error);
        orange_blob_check_put_u32(blob, "connected_time", entry->connected_time, error);
        orange_blob_check_put_u32(blob, "thr", entry->thr, error);
        orange_blob_check_put_bool(blob, "authorized", entry->is_authorized, error);
        orange_blob_check_put_bool(blob, "authenticated", entry->is_authenticated, error);
        orange_blob_check_put_string(blob, "preamble", entry->is_preamble_short ? "short" : "long", error);
        orange_blob_check_put_bool(blob, "wme", entry->is_wme, error);
        orange_blob_check_put_bool(blob, "mfp", entry->is_mfp, error);
        orange_blob_check_put_bool(blob, "tdls", entry->is_tdls, error);
        orange_blob_check_put_u16(blob, "llid", entry->llid, error);
        orange_blob_check_put_u16(blob, "plid", entry->plid, error);
        orange_blob_check_put_string(blob, "plink_state", entry->plink_state, error);
        orange_blob_check_put_string(blob, "local_ps", entry->local_ps, error);
        orange_blob_check_put_string(blob, "peer_ps", entry->peer_ps, error);
        orange_blob_check_put_string(blob, "nonpeer_ps", entry->nonpeer_ps, error);

        const orange_blob_offset_t rx_table = orange_blob_check_open_table(blob, "rx", rx_table, error);

        orange_blob_check_put_u64(blob, "drop_misc", entry->rx_drop_misc, error);
        orange_blob_check_put_u64(blob, "bytes", entry->rx_bytes, error);
        orange_blob_check_put_u32(blob, "packets", entry->rx_packets, error);

        if (_iwinfo_get_rateinfo(blob, &entry->rx_rate) != 0) {
            goto error;
        }

        orange_blob_close_table(blob, rx_table);

        const orange_blob_offset_t tx_table = orange_blob_check_open_table(blob, "tx", tx_table, error);

        orange_blob_check_put_u32(blob, "failed", entry->tx_failed, error);
        orange_blob_check_put_u32(blob, "retries", entry->tx_retries, error);
        orange_blob_check_put_u32(blob, "packets", entry->tx_packets, error);
        orange_blob_check_put_u64(blob, "bytes", entry->tx_bytes, error);

        if (_iwinfo_get_rateinfo(blob, &entry->tx_rate) != 0) {
            goto error;
        }

        orange_blob_close_table(blob, tx_table);

        if (mac_addr == NULL) {
            orange_blob_close_table(blob, table_entry);
        } else {
            orange_blob_close_table(blob, result_table);

            iwinfo_finish();
            pthread_mutex_unlock(&g_iwinfo_lock);

            return 0;
        }
    }

    if (mac_addr == NULL) {
        orange_blob_close_array(blob, array);
    }
    orange_blob_close_table(blob, result_table);

    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return 0;

error:
    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return -1;
}

static int r_iwinfo_freqlist(const struct orange_rpc_id * id, const struct orange_session * session,
                             const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "ifname", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }
    };

    if (orange_blob_field_parse_table_values(args, policy, 1) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

    const char * ifname = orange_blob_field_get_string(policy[0].value);

    pthread_mutex_lock(&g_iwinfo_lock);

    const struct iwinfo_ops * iwinfo = iwinfo_backend(ifname);
    if (iwinfo == NULL) {
        ERROR("Failed to get iwinfo backend!\n");
        orange_blob_add_jsonrpc_error(blob, -1, "Failed to get iwinfo backend!");
        return 1;
    }

    char buf[IWINFO_BUFSIZE] = { 0 };
    int len = 0;
    if (iwinfo->freqlist(ifname, buf, &len) != 0 || (size_t)(len) > sizeof(buf)) {
        ERROR("Failed to call freqlist!\n");

        iwinfo_finish();
        pthread_mutex_unlock(&g_iwinfo_lock);

        orange_blob_add_jsonrpc_error(blob, -1, "Failed to call freqlist!");
        return 1;
    }

    int channel = -1;
    if (iwinfo->channel(ifname, &channel) != 0) {
        channel = -1;
    }

    const orange_blob_offset_t result_table = orange_blob_check_open_table(blob, "result", result_table, error);

    const orange_blob_offset_t array = orange_blob_check_open_array(blob, "results", array, error);

    for (size_t i = 0; i + sizeof(struct iwinfo_freqlist_entry) <= (size_t)(len); i += sizeof(struct iwinfo_freqlist_entry)) {
        const struct iwinfo_freqlist_entry * entry = (const struct iwinfo_freqlist_entry *)(buf + i);

        const orange_blob_offset_t table_entry = orange_blob_open_table(blob);
        if (table_entry == ORANGE_BLOB_INVALID_OFFSET) {
            goto error;
        }

        orange_blob_check_put_u32(blob, "band", iwinfo_band2ghz(entry->band), error);
        orange_blob_check_put_u8(blob, "channel", entry->channel, error);
        orange_blob_check_put_u32(blob, "mhz", entry->mhz, error);
        orange_blob_check_put_bool(blob, "restricted", entry->restricted, error);

        if (_iwinfo_get_bit_array(blob, "flags", entry->flags, IWINFO_FREQ_FLAG_NAMES,
            IWINFO_FREQ_FLAG_COUNT, true, 0) != 0) {
            goto error;
        }

        if (channel >= 0) {
            orange_blob_check_put_bool(blob, "active", entry->channel == channel, error);
        }

        orange_blob_close_table(blob, table_entry);
    }

    orange_blob_close_array(blob, array);
    orange_blob_close_table(blob, result_table);

    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return 0;

error:
    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return -1;
}

static int r_iwinfo_txpowerlist(const struct orange_rpc_id * id, const struct orange_session * session,
                                const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "ifname", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }
    };

    if (orange_blob_field_parse_table_values(args, policy, 1) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

    const char * ifname = orange_blob_field_get_string(policy[0].value);

    pthread_mutex_lock(&g_iwinfo_lock);

    const struct iwinfo_ops * iwinfo = iwinfo_backend(ifname);
    if (iwinfo == NULL) {
        ERROR("Failed to get iwinfo backend!\n");
        orange_blob_add_jsonrpc_error(blob, -1, "Failed to get iwinfo backend!");
        return 1;
    }

    char buf[IWINFO_BUFSIZE] = { 0 };
    int len = 0;
    if (iwinfo->txpwrlist(ifname, buf, &len) != 0 || (size_t)(len) > sizeof(buf)) {
        ERROR("Failed to call txpwrlist!\n");

        iwinfo_finish();
        pthread_mutex_unlock(&g_iwinfo_lock);

        orange_blob_add_jsonrpc_error(blob, -1, "Failed to call txpwrlist!");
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

    const orange_blob_offset_t result_table = orange_blob_check_open_table(blob, "result", result_table, error);

    const orange_blob_offset_t array = orange_blob_check_open_array(blob, "results", array, error);

    for (size_t i = 0; i + sizeof(struct iwinfo_txpwrlist_entry) <= (size_t)(len); i += sizeof(struct iwinfo_txpwrlist_entry)) {
        const struct iwinfo_txpwrlist_entry * entry = (const struct iwinfo_txpwrlist_entry *)(buf + i);

        const orange_blob_offset_t table_entry = orange_blob_open_table(blob);
        if (table_entry == ORANGE_BLOB_INVALID_OFFSET) {
            goto error;
        }

        orange_blob_check_put_i64(blob, "dbm", (int64_t)(entry->dbm) + txpower_offset, error);
        orange_blob_check_put_i32(blob, "mw", iwinfo_dbm2mw((int)(entry->dbm) + txpower_offset), error);

        if (txpower >= 0) {
            orange_blob_check_put_bool(blob, "active", entry->dbm == txpower, error);
        }

        orange_blob_close_table(blob, table_entry);
    }

    orange_blob_close_array(blob, array);
    orange_blob_close_table(blob, result_table);

    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return 0;

error:
    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return -1;
}

static int r_iwinfo_countrylist(const struct orange_rpc_id * id, const struct orange_session * session,
                                const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "ifname", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }
    };

    if (orange_blob_field_parse_table_values(args, policy, 1) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

    const char * ifname = orange_blob_field_get_string(policy[0].value);

    pthread_mutex_lock(&g_iwinfo_lock);

    const struct iwinfo_ops * iwinfo = iwinfo_backend(ifname);
    if (iwinfo == NULL) {
        ERROR("Failed to get iwinfo backend!\n");
        orange_blob_add_jsonrpc_error(blob, -1, "Failed to get iwinfo backend!");
        return 1;
    }

    char buf[IWINFO_BUFSIZE] = { 0 };
    int len = 0;
    if (iwinfo->countrylist(ifname, buf, &len) != 0 || (size_t)(len) > sizeof(buf)) {
        ERROR("Failed to call countrylist!\n");

        iwinfo_finish();
        pthread_mutex_unlock(&g_iwinfo_lock);

        orange_blob_add_jsonrpc_error(blob, -1, "Failed to call countrylist!");
        return 1;
    }

    char current[IWINFO_BUFSIZE] = { 0 };
    if (iwinfo->country(ifname, current) != 0) {
        current[0] = '\0';
    }

    const orange_blob_offset_t result_table = orange_blob_check_open_table(blob, "result", result_table, error);

    const orange_blob_offset_t array = orange_blob_check_open_array(blob, "results", array, error);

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

        const orange_blob_offset_t table_entry = orange_blob_open_table(blob);
        if (table_entry == ORANGE_BLOB_INVALID_OFFSET) {
            goto error;
        }

        orange_blob_check_put_string(blob, "code", country->ccode, error);
        orange_blob_check_put_string(blob, "country", label->name, error);

        char iso3166[16] = { 0 };
        const int snprintf_ret = snprintf(iso3166, sizeof(iso3166), "%c%c", label->iso3166 >> 8, label->iso3166 & 0xff);
        if (snprintf_ret > 0 && snprintf_ret < sizeof(iso3166)) {
            orange_blob_check_put_string(blob, "iso3166", iso3166, error);
        }

        if (current[0] != '\0') {
            orange_blob_check_put_bool(blob, "active", strncmp(country->ccode, current, 2) == 0, error);
        }

        orange_blob_close_table(blob, table_entry);
    }

    orange_blob_close_array(blob, array);
    orange_blob_close_table(blob, result_table);

    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return 0;

error:
    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return -1;
}

static int r_iwinfo_survey(const struct orange_rpc_id * id, const struct orange_session * session,
                           const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "ifname", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }
    };

    if (orange_blob_field_parse_table_values(args, policy, 1) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

    const char * ifname = orange_blob_field_get_string(policy[0].value);

    pthread_mutex_lock(&g_iwinfo_lock);

    const struct iwinfo_ops * iwinfo = iwinfo_backend(ifname);
    if (iwinfo == NULL) {
        ERROR("Failed to get iwinfo backend!\n");
        orange_blob_add_jsonrpc_error(blob, -1, "Failed to get iwinfo backend!");
        return 1;
    }

    char buf[IWINFO_BUFSIZE] = { 0 };
    int len = 0;
    if (iwinfo->survey(ifname, buf, &len) != 0 || (size_t)(len) > sizeof(buf)) {
        ERROR("Failed to call survey!\n");

        iwinfo_finish();
        pthread_mutex_unlock(&g_iwinfo_lock);

        orange_blob_add_jsonrpc_error(blob, -1, "Failed to call survey!");
        return 1;
    }

    char current[IWINFO_BUFSIZE] = { 0 };
    if (iwinfo->country(ifname, current) != 0) {
        current[0] = '\0';
    }

    const orange_blob_offset_t result_table = orange_blob_check_open_table(blob, "result", result_table, error);

    const orange_blob_offset_t array = orange_blob_check_open_array(blob, "results", array, error);

    for (size_t i = 0; i + sizeof(struct iwinfo_survey_entry) <= (size_t)(len); i += sizeof(struct iwinfo_survey_entry)) {
        const struct iwinfo_survey_entry * entry = (const struct iwinfo_survey_entry *)(buf + i);

        const orange_blob_offset_t table_entry = orange_blob_open_table(blob);
        if (table_entry == ORANGE_BLOB_INVALID_OFFSET) {
            goto error;
        }

        orange_blob_check_put_u32(blob, "mhz", entry->mhz, error);
        orange_blob_check_put_u8(blob, "noise", entry->noise, error);
        orange_blob_check_put_u64(blob, "active_time", entry->active_time, error);
        orange_blob_check_put_u64(blob, "busy_time", entry->busy_time, error);
        orange_blob_check_put_u64(blob, "busy_time_ext", entry->busy_time_ext, error);
        orange_blob_check_put_u64(blob, "rx_time", entry->rxtime, error);
        orange_blob_check_put_u64(blob, "tx_time", entry->txtime, error);

        orange_blob_close_table(blob, table_entry);
    }

    orange_blob_close_array(blob, array);
    orange_blob_close_table(blob, result_table);

    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return 0;

error:
    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return -1;
}

static int r_iwinfo_phyname(const struct orange_rpc_id * id, const struct orange_session * session,
                            const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "section", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }
    };

    if (orange_blob_field_parse_table_values(args, policy, 1) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

    const char * section = orange_blob_field_get_string(policy[0].value);

    const orange_blob_offset_t table = orange_blob_check_open_table(blob, "result", table, error);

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
            orange_blob_check_put_string(blob, "phyname", buf, error);
            orange_blob_close_table(blob, table);

            iwinfo_finish();
            pthread_mutex_unlock(&g_iwinfo_lock);

            return 0;
        }
    }

    orange_blob_close_table(blob, table);

    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return 0;

error:
    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return -1;
}

int orange_rpc_impl_publish_iwinfo_api(struct orange_hashmap * method_map) {
    int ret = 0;
    ret |= orange_rpc_impl_publish_method(method_map, "/iwinfo", "devices", r_iwinfo_devices);
    ret |= orange_rpc_impl_publish_method(method_map, "/iwinfo", "info", r_iwinfo_info);
    ret |= orange_rpc_impl_publish_method(method_map, "/iwinfo", "scan", r_iwinfo_scan);
    ret |= orange_rpc_impl_publish_method(method_map, "/iwinfo", "assoclist", r_iwinfo_assoclist);
    ret |= orange_rpc_impl_publish_method(method_map, "/iwinfo", "freqlist", r_iwinfo_freqlist);
    ret |= orange_rpc_impl_publish_method(method_map, "/iwinfo", "txpowerlist", r_iwinfo_txpowerlist);
    ret |= orange_rpc_impl_publish_method(method_map, "/iwinfo", "countrylist", r_iwinfo_countrylist);
    ret |= orange_rpc_impl_publish_method(method_map, "/iwinfo", "survey", r_iwinfo_survey);
    ret |= orange_rpc_impl_publish_method(method_map, "/iwinfo", "phyname", r_iwinfo_phyname);
    return ret;
}

#endif
#endif