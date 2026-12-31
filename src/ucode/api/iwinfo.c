//
// Created by Riley J. Theriault (she/her) on 12/9/26.
// Email: rileyjtheriault@gmail.com
//

#include "iwinfo.h"

#ifdef ORANGE_WITH_IWINFO

#include <dirent.h>
#include <iwinfo.h>


#include <ucode/lib.h>

#include "internal.h"
#include "system/iwinfo.h"
#include "ucode/orange_ucode.h"
#include "ucode/orange_ucpolicy.h"
#include "blobpack/orange_blob_json_enc.h"

static uc_value_t * u_iwinfo_devices(uc_vm_t * vm, const size_t nargs) {
    if (orange_ucpolicy_check_args("IWINFO.devices", vm, nargs, NULL, 0) != 0) {
        return NULL;
    }

    pthread_mutex_lock(&g_iwinfo_lock);

    DIR * dir = opendir("/sys/class/net");
    const char * error;
    if (dir == NULL) {
        error = "Failed to open directory /sys/class/net!";
        goto error;
    }

    uc_value_t * array = ucv_array_new(vm);
    if (array == NULL) {
        closedir(dir);
        error = "Failed to create new ucode array!";
        goto error;
    }

    const struct dirent * ent;
    while ((ent = readdir(dir)) != NULL) {
        if (ent->d_type != DT_LNK) {
            continue;
        }

        if (iwinfo_type(ent->d_name) != NULL) {
            uc_value_t * dir_name = ucv_string_new(ent->d_name);
            if (dir_name == NULL) {
                closedir(dir);
                error = "Failed to create new ucode string!";
                goto error;
            }

            ucv_array_push(array, dir_name);
        }
    }

    closedir(dir);

    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return array;

error:
    pthread_mutex_unlock(&g_iwinfo_lock);
    ERROR("%s\n", error);
    uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, error);
    return NULL;
}

static uc_value_t * u_iwinfo_info(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "ifname", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED }
    };

    if (orange_ucpolicy_check_args("IWINFO.info", vm, nargs, policy, 1) != 0) {
        return NULL;
    }

    const char * ifname = ucv_string_get(policy[0].value);

    struct orange_blob blob = { 0 };
    if (orange_blob_init(&blob, 0) != 0) {
        ERROR("Failed to initialize binary blob!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to initialize binary blob!");
        return NULL;
    }

    const int ret = orange_iwinfo_info(ifname, &blob);
    if (ret < 0) {
        goto error;
    }

    if (ret > 0) {
        char * json = NULL;
        size_t json_len = 0;
        if (orange_blob_field_to_json(orange_blob_field_first_child(orange_blob_head(&blob)), &json, &json_len) != 0) {
            orange_blob_free(&blob);
            uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to format error!");
            return NULL;
        }
        orange_blob_free(&blob);
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Error: %s", json);
        free(json);
        return NULL;
    }

    uc_value_t * res = NULL;
    if (orange_ucode_blob_field_to_ucv(vm, orange_blob_field_first_child(orange_blob_head(&blob)), &res) != 0) {
        goto error;
    }

    orange_blob_free(&blob);
    return res;

error:
    orange_blob_free(&blob);
    uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Internal error!");
    return NULL;
}

static uc_value_t * u_iwinfo_scan(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "ifname", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED }
    };

    if (orange_ucpolicy_check_args("IWINFO.scan", vm, nargs, policy, 1) != 0) {
        return NULL;
    }

    const char * ifname = ucv_string_get(policy[0].value);

    struct orange_blob blob = { 0 };
    if (orange_blob_init(&blob, 0) != 0) {
        ERROR("Failed to initialize binary blob!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to initialize binary blob!");
        return NULL;
    }

    const int ret = orange_iwinfo_scan(ifname, &blob);
    if (ret < 0) {
        goto error;
    }

    if (ret > 0) {
        char * json = NULL;
        size_t json_len = 0;
        if (orange_blob_field_to_json(orange_blob_field_first_child(orange_blob_head(&blob)), &json, &json_len) != 0) {
            orange_blob_free(&blob);
            uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to format error!");
            return NULL;
        }
        orange_blob_free(&blob);
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Error: %s", json);
        free(json);
        return NULL;
    }

    uc_value_t * res = NULL;
    if (orange_ucode_blob_field_to_ucv(vm, orange_blob_field_first_child(orange_blob_head(&blob)), &res) != 0) {
        goto error;
    }

    orange_blob_free(&blob);
    return res;

error:
    orange_blob_free(&blob);
    uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Internal error!");
    return NULL;
}

static uc_value_t * u_iwinfo_assoclist(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "ifname", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED },
        { .name = "mac", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_OPTIONAL }
    };

    if (orange_ucpolicy_check_args("IWINFO.assoclist", vm, nargs, policy, 2) != 0) {
        return NULL;
    }

    const char * ifname = ucv_string_get(policy[0].value);
    const char * mac = policy[1].value != NULL ? ucv_string_get(policy[1].value) : NULL;

    struct orange_blob blob = { 0 };
    if (orange_blob_init(&blob, 0) != 0) {
        ERROR("Failed to initialize binary blob!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to initialize binary blob!");
        return NULL;
    }

    const int ret = orange_iwinfo_assoclist(ifname, mac, &blob);
    if (ret < 0) {
        goto error;
    }

    if (ret > 0) {
        char * json = NULL;
        size_t json_len = 0;
        if (orange_blob_field_to_json(orange_blob_field_first_child(orange_blob_head(&blob)), &json, &json_len) != 0) {
            orange_blob_free(&blob);
            uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to format error!");
            return NULL;
        }
        orange_blob_free(&blob);
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Error: %s", json);
        free(json);
        return NULL;
    }

    uc_value_t * res = NULL;
    if (orange_ucode_blob_field_to_ucv(vm, orange_blob_field_first_child(orange_blob_head(&blob)), &res) != 0) {
        goto error;
    }

    orange_blob_free(&blob);
    return res;

error:
    orange_blob_free(&blob);
    uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Internal error!");
    return NULL;
}

static uc_value_t * u_iwinfo_freqlist(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "ifname", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED }
    };

    if (orange_ucpolicy_check_args("IWINFO.freqlist", vm, nargs, policy, 1) != 0) {
        return NULL;
    }

    const char * ifname = ucv_string_get(policy[0].value);

    struct orange_blob blob = { 0 };
    if (orange_blob_init(&blob, 0) != 0) {
        ERROR("Failed to initialize binary blob!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to initialize binary blob!");
        return NULL;
    }

    const int ret = orange_iwinfo_freqlist(ifname, &blob);
    if (ret < 0) {
        goto error;
    }

    if (ret > 0) {
        char * json = NULL;
        size_t json_len = 0;
        if (orange_blob_field_to_json(orange_blob_field_first_child(orange_blob_head(&blob)), &json, &json_len) != 0) {
            orange_blob_free(&blob);
            uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to format error!");
            return NULL;
        }
        orange_blob_free(&blob);
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Error: %s", json);
        free(json);
        return NULL;
    }

    uc_value_t * res = NULL;
    if (orange_ucode_blob_field_to_ucv(vm, orange_blob_field_first_child(orange_blob_head(&blob)), &res) != 0) {
        goto error;
    }

    orange_blob_free(&blob);
    return res;

error:
    orange_blob_free(&blob);
    uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Internal error!");
    return NULL;
}

static uc_value_t * u_iwinfo_txpowerlist(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "ifname", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED }
    };

    if (orange_ucpolicy_check_args("IWINFO.txpowerlist", vm, nargs, policy, 1) != 0) {
        return NULL;
    }

    const char * ifname = ucv_string_get(policy[0].value);

    struct orange_blob blob = { 0 };
    if (orange_blob_init(&blob, 0) != 0) {
        ERROR("Failed to initialize binary blob!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to initialize binary blob!");
        return NULL;
    }

    const int ret = orange_iwinfo_txpowerlist(ifname, &blob);
    if (ret < 0) {
        goto error;
    }

    if (ret > 0) {
        char * json = NULL;
        size_t json_len = 0;
        if (orange_blob_field_to_json(orange_blob_field_first_child(orange_blob_head(&blob)), &json, &json_len) != 0) {
            orange_blob_free(&blob);
            uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to format error!");
            return NULL;
        }
        orange_blob_free(&blob);
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Error: %s", json);
        free(json);
        return NULL;
    }

    uc_value_t * res = NULL;
    if (orange_ucode_blob_field_to_ucv(vm, orange_blob_field_first_child(orange_blob_head(&blob)), &res) != 0) {
        goto error;
    }

    orange_blob_free(&blob);
    return res;

error:
    orange_blob_free(&blob);
    uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Internal error!");
    return NULL;
}

static uc_value_t * u_iwinfo_countrylist(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "ifname", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED }
    };

    if (orange_ucpolicy_check_args("IWINFO.countrylist", vm, nargs, policy, 1) != 0) {
        return NULL;
    }

    const char * ifname = ucv_string_get(policy[0].value);

    struct orange_blob blob = { 0 };
    if (orange_blob_init(&blob, 0) != 0) {
        ERROR("Failed to initialize binary blob!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to initialize binary blob!");
        return NULL;
    }

    const int ret = orange_iwinfo_countrylist(ifname, &blob);
    if (ret < 0) {
        goto error;
    }

    if (ret > 0) {
        char * json = NULL;
        size_t json_len = 0;
        if (orange_blob_field_to_json(orange_blob_field_first_child(orange_blob_head(&blob)), &json, &json_len) != 0) {
            orange_blob_free(&blob);
            uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to format error!");
            return NULL;
        }
        orange_blob_free(&blob);
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Error: %s", json);
        free(json);
        return NULL;
    }

    uc_value_t * res = NULL;
    if (orange_ucode_blob_field_to_ucv(vm, orange_blob_field_first_child(orange_blob_head(&blob)), &res) != 0) {
        goto error;
    }

    orange_blob_free(&blob);
    return res;

error:
    orange_blob_free(&blob);
    uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Internal error!");
    return NULL;
}

static uc_value_t * u_iwinfo_survey(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "ifname", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED }
    };

    if (orange_ucpolicy_check_args("IWINFO.survey", vm, nargs, policy, 1) != 0) {
        return NULL;
    }

    const char * ifname = ucv_string_get(policy[0].value);

    struct orange_blob blob = { 0 };
    if (orange_blob_init(&blob, 0) != 0) {
        ERROR("Failed to initialize binary blob!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to initialize binary blob!");
        return NULL;
    }

    const int ret = orange_iwinfo_survey(ifname, &blob);
    if (ret < 0) {
        goto error;
    }

    if (ret > 0) {
        char * json = NULL;
        size_t json_len = 0;
        if (orange_blob_field_to_json(orange_blob_field_first_child(orange_blob_head(&blob)), &json, &json_len) != 0) {
            orange_blob_free(&blob);
            uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to format error!");
            return NULL;
        }
        orange_blob_free(&blob);
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Error: %s", json);
        free(json);
        return NULL;
    }

    uc_value_t * res = NULL;
    if (orange_ucode_blob_field_to_ucv(vm, orange_blob_field_first_child(orange_blob_head(&blob)), &res) != 0) {
        goto error;
    }

    orange_blob_free(&blob);
    return res;

error:
    orange_blob_free(&blob);
    uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Internal error!");
    return NULL;
}

static uc_value_t * u_iwinfo_phyname(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "section", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED }
    };

    if (orange_ucpolicy_check_args("IWINFO.phyname", vm, nargs, policy, 1) != 0) {
        return NULL;
    }

    const char * section = ucv_string_get(policy[0].value);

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
            uc_value_t * phyname = ucv_string_new(buf);
            if (phyname == NULL) {
                iwinfo_finish();
                pthread_mutex_unlock(&g_iwinfo_lock);
                ERROR("Failed to create new ucode string!\n");
                uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to create new ucode string!");
                return NULL;
            }
            return phyname;
        }
    }

    iwinfo_finish();
    pthread_mutex_unlock(&g_iwinfo_lock);

    return NULL;
}

void orange_ucode_publish_iwinfo_api(uc_vm_t * vm) {
    uc_value_t * scope = uc_vm_scope_get(vm);
    if (ucv_type(scope) != UC_OBJECT) {
        ERROR("ucode scope is not an object!\n");
        return;
    }

    uc_value_t * iwinfo_object = ucv_object_new(vm);
    if (iwinfo_object == NULL) {
        ERROR("Failed to create new ucode object!\n");
        return;
    }

    ucv_object_add(iwinfo_object, "devices", ucv_cfunction_new("devices", u_iwinfo_devices));
    ucv_object_add(iwinfo_object, "info", ucv_cfunction_new("info", u_iwinfo_info));
    ucv_object_add(iwinfo_object, "scan", ucv_cfunction_new("scan", u_iwinfo_scan));
    ucv_object_add(iwinfo_object, "assoclist", ucv_cfunction_new("assoclist", u_iwinfo_assoclist));
    ucv_object_add(iwinfo_object, "freqlist", ucv_cfunction_new("freqlist", u_iwinfo_freqlist));
    ucv_object_add(iwinfo_object, "txpowerlist", ucv_cfunction_new("txpowerlist", u_iwinfo_txpowerlist));
    ucv_object_add(iwinfo_object, "countrylist", ucv_cfunction_new("countrylist", u_iwinfo_countrylist));
    ucv_object_add(iwinfo_object, "survey", ucv_cfunction_new("survey", u_iwinfo_survey));
    ucv_object_add(iwinfo_object, "phyname", ucv_cfunction_new("phyname", u_iwinfo_phyname));

    ucv_object_add(scope, "IWINFO", iwinfo_object);
}

#endif