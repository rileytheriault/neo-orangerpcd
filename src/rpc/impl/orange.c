//
// Created by Riley J. Theriault (she/her) on 12/12/26.
// Email: rileyjtheriault@gmail.com
//

#include "orange.h"

#include "orange_rpc_impl.h"
#include "shared/uci.h"
#include "ucode/orange_ucexception.h"
#include "utils/base32.h"
#include "utils/build.h"
#include "utils/crypto/sha256.h"
#include "utils/crypto/totp.h"

static int r_orange_add_totp(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
                             const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "username", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true },
        { .name = "secret", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true },
        { .name = "time_step", .type = ORANGE_BLOB_FIELD_INT32, .value = NULL, .required = false },
        { .name = "current_totp", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }
    };

    if (orange_blob_field_parse_table_values(args, policy, 4) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

    const char * username = orange_blob_field_get_string(policy[0].value);
    const char * secret = orange_blob_field_get_string(policy[1].value);
    const int32_t time_step = policy[2].value != NULL ? (int32_t)(orange_blob_field_get_int(policy[2].value)) : 30;
    const char * current_totp = orange_blob_field_get_string(policy[3].value);

    uint8_t * decoded_secret = NULL;
    size_t decoded_len = 0;
    if (base32_decode(secret, orange_blob_field_data_length(policy[1].value) - 1, &decoded_secret, &decoded_len) != 0) {
        ERROR("Failed to decode TOTP secret! Must be base32 encoded string!\n");
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_CODE_INVALID_PARAMS, "Failed to decode TOTP secret! Must be base32 encoded string!");
        return 1;
    }

    char expected_totp[16] = { 0 };
    if (totp_generate_hmac_sha1(decoded_secret, decoded_len, time_step, 6, expected_totp, sizeof(expected_totp)) != 0) {
        free(decoded_secret);
        ERROR("Failed to generate expected TOTP!\n");
        orange_blob_add_jsonrpc_error(blob, -1, "Failed to generate expected TOTP!");
        return 1;
    }
    if (strcmp(current_totp, expected_totp) != 0) {
        free(decoded_secret);
        ERROR("Provided TOTP does not match expected TOTP for given secret!\n");
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_CODE_INVALID_PARAMS, "Provided TOTP does not match expected TOTP for given secret!");
        return 1;
    }

    const struct orange_string username_str = { .ptr = (char *)(username), .len = orange_blob_field_data_length(policy[0].value) - 1 };
    struct orange_blob uci_modifications = { 0 };

    pthread_mutex_lock(&ctx->lock);

    size_t user_idx = 0;
    if (orange_hashmap_find(&ctx->users, &username_str, &user_idx) != 0) {
        free(decoded_secret);
        pthread_mutex_unlock(&ctx->lock);
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_USER_NOT_FOUND);
        return 1;
    }

    struct orange_user * user = orange_hashmap_get_index_value(&ctx->users, user_idx, struct orange_user);
    if (strcmp(user->username.ptr, session->user->username.ptr) == 0) {
        goto access_ok;
    }
    bool access = false;
    if (orange_session_access(session, "orange", "admin",
        "accounts", "w", &access) != 0 || !access) {
        goto bad_access;
    }

access_ok:
    if (orange_blob_init(&uci_modifications, 0) != 0) {
        free(decoded_secret);
        pthread_mutex_unlock(&ctx->lock);
        ERROR("Failed to initialize blob!\n");
        return -1;
    }

    const orange_blob_offset_t config_table = orange_blob_open_table(&uci_modifications);
    orange_blob_put_field(&uci_modifications, policy[0].value);
    const orange_blob_offset_t section_table = orange_blob_open_table(&uci_modifications);
    orange_blob_put_string(&uci_modifications, "totp_enabled");
    orange_blob_put_string(&uci_modifications, "1");
    orange_blob_put_string(&uci_modifications, "totp_time_step");
    char time_step_str[16];
    const int snprintf_ret = snprintf(time_step_str, sizeof(time_step_str), "%u", time_step);
    if (snprintf_ret < 0 || snprintf_ret >= sizeof(time_step_str)) {
        orange_blob_free(&uci_modifications);
        free(decoded_secret);
        pthread_mutex_unlock(&ctx->lock);
        ERROR("Failed to format time step!\n");
        return -1;
    }
    orange_blob_put_string(&uci_modifications, time_step_str);
    orange_blob_put_string(&uci_modifications, "totp_secret");
    orange_blob_put_field(&uci_modifications, policy[1].value);
    orange_blob_close_table(&uci_modifications, section_table);
    orange_blob_close_table(&uci_modifications, config_table);
    
    const int ret = orange_uci_modify_sections("orange",
        orange_blob_offset_to_field(&uci_modifications, config_table),
        true, true, session);
    orange_blob_free(&uci_modifications);
    if (ret > 0) {
        free(decoded_secret);
        pthread_mutex_unlock(&ctx->lock);
        return -1;
        ERROR("No uci access to the 'orange' uci config! Can't set totp!\n");
    }

    if (ret < 0) {
        free(decoded_secret);
        pthread_mutex_unlock(&ctx->lock);
        ERROR("Failed to modify uci config!\n");
        return -1;
    }

    if (orange_uci_commit("orange", true, session) != 0) {
        free(decoded_secret);
        pthread_mutex_unlock(&ctx->lock);
        ERROR("Failed to commit uci config!\n");
        return -1;
    }

    pthread_mutex_lock(&user->lock);

    user->has_totp = true;
    user->totp_time_step = time_step;
    if (user->totp_secret != NULL) {
        sha256_explicit_bzero(user->totp_secret, user->totp_secret_len);
        free(user->totp_secret);
        user->totp_secret = NULL;
    }
    user->totp_secret = decoded_secret;
    user->totp_secret_len = decoded_len;

    pthread_mutex_unlock(&user->lock);
    pthread_mutex_unlock(&ctx->lock);

    orange_blob_put_string(blob, "result");
    const orange_blob_offset_t res_table = orange_blob_open_table(blob);
    orange_blob_put_string(blob, "success");
    orange_blob_put_bool(blob, true);
    orange_blob_close_table(blob, res_table);

    return 0;
bad_access:
    free(decoded_secret);
    pthread_mutex_unlock(&ctx->lock);
    orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_ACCESS_DENIED);
    return 1;
}

static int r_orange_remove_totp(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
                                const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "username", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true }
    };

    if (orange_blob_field_parse_table_values(args, policy, 1) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

    const char * username = orange_blob_field_get_string(policy[0].value);

    const struct orange_string username_str = { .ptr = (char *)(username), .len = orange_blob_field_data_length(policy[0].value) - 1 };
    struct orange_blob uci_modifications = { 0 };

    pthread_mutex_lock(&ctx->lock);

    size_t user_idx = 0;
    if (orange_hashmap_find(&ctx->users, &username_str, &user_idx) != 0) {
        pthread_mutex_unlock(&ctx->lock);
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_USER_NOT_FOUND);
        return 1;
    }

    struct orange_user * user = orange_hashmap_get_index_value(&ctx->users, user_idx, struct orange_user);
    if (strcmp(user->username.ptr, session->user->username.ptr) == 0) {
        goto access_ok;
    }
    bool access = false;
    if (orange_session_access(session, "orange", "admin",
        "accounts", "w", &access) != 0 || !access) {
        goto bad_access;
    }

access_ok:
    if (orange_blob_init(&uci_modifications, 0) != 0) {
        ERROR("Failed to initialize blob!\n");
        pthread_mutex_unlock(&user->lock);
        pthread_mutex_unlock(&ctx->lock);
        return -1;
    }

    {
        const orange_blob_offset_t config_table = orange_blob_open_table(&uci_modifications);
        orange_blob_put_field(&uci_modifications, policy[0].value);
        const orange_blob_offset_t section_table = orange_blob_open_table(&uci_modifications);
        orange_blob_put_string(&uci_modifications, "totp_enabled");
        orange_blob_put_string(&uci_modifications, "0");
        orange_blob_close_table(&uci_modifications, section_table);
        orange_blob_close_table(&uci_modifications, config_table);

        const int ret = orange_uci_modify_sections("orange",
            orange_blob_offset_to_field(&uci_modifications, config_table),
            true, true, session);
        if (ret > 0) {
            ERROR("No uci access to the 'orange' uci config! Can't disable totp for user %s!\n", username);
            orange_blob_free(&uci_modifications);
            pthread_mutex_unlock(&ctx->lock);
            return -1;
        }

        if (ret < 0) {
            orange_blob_free(&uci_modifications);
            pthread_mutex_unlock(&ctx->lock);
            return -1;
        }
    }
    orange_blob_reset(&uci_modifications);
    {
        const orange_blob_offset_t config_table = orange_blob_open_table(&uci_modifications);
        orange_blob_put_string(&uci_modifications, username);
        const orange_blob_offset_t section_array = orange_blob_open_array(&uci_modifications);
        orange_blob_put_string(&uci_modifications, "totp_time_step");
        orange_blob_put_string(&uci_modifications, "totp_secret");
        orange_blob_close_array(&uci_modifications, section_array);
        orange_blob_close_table(&uci_modifications, config_table);

        const int ret = orange_uci_delete_sections("orange",
            orange_blob_offset_to_field(&uci_modifications, config_table), session);
        if (ret > 0) {
            ERROR("No uci access to the 'orange' uci config! Can't remove totp for user %s!\n", username);
            orange_blob_free(&uci_modifications);
            pthread_mutex_unlock(&ctx->lock);
            return -1;
        }

        if (ret < 0) {
            ERROR("Failed to modify uci config!\n");
            orange_blob_free(&uci_modifications);
            pthread_mutex_unlock(&ctx->lock);
            return -1;
        }
    }

    orange_blob_free(&uci_modifications);

    if (orange_uci_commit("orange", true, session) != 0) {
        ERROR("Failed to commit uci config!\n");
        pthread_mutex_unlock(&user->lock);
        pthread_mutex_unlock(&ctx->lock);
        return -1;
    }

    user->has_totp = false;
    user->totp_time_step = 0;
    if (user->totp_secret != NULL) {
        sha256_explicit_bzero(user->totp_secret, user->totp_secret_len);
        free(user->totp_secret);
        user->totp_secret = NULL;
    }
    user->totp_secret = 0;

    pthread_mutex_unlock(&user->lock);
    pthread_mutex_unlock(&ctx->lock);

    const orange_blob_offset_t res_table = orange_blob_check_open_table(blob, "result", res_table, error);
    orange_blob_check_put_bool(blob, "success", true, error);
    orange_blob_close_table(blob, res_table);

    return 0;
bad_access:
    pthread_mutex_unlock(&ctx->lock);
    orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_ACCESS_DENIED);
    return 1;
error:
    return -1;
}

static int r_orange_generate_totp_secret(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
                                         const struct orange_blob_field * args, struct orange_blob * blob) {
    FILE * urandom = fopen("/dev/urandom", "rb");
    if (urandom == NULL) {
        ERROR("Failed to open /dev/urandom!");
        orange_blob_add_jsonrpc_error(blob, -1, "Failed to open /dev/urandom!");
        return 1;
    }

    uint8_t buf[20];
    if (fread(buf, 1, sizeof(buf), urandom) != sizeof(buf)) {
        fclose(urandom);
        ERROR("Failed to read from /dev/urandom!\n");
        orange_blob_add_jsonrpc_error(blob, -1, "Failed to read from /dev/urandom!");
        return 1;
    }
    fclose(urandom);

    char * base32 = NULL;
    size_t base32_len = 0;
    if (base32_encode(buf, sizeof(buf), &base32, &base32_len) != 0) {
        ERROR("Failed to encode secret bytes to base32!\n");
        orange_blob_add_jsonrpc_error(blob, -1, "Failed to encode secret bytes to base32!");
        return 1;
    }
    DEBUG("%s\n", base32);

    const orange_blob_offset_t res_table = orange_blob_check_open_table(blob, "result", res_table, error);
    orange_blob_check_put_string(blob, "secret", base32, error);
    free(base32);
    orange_blob_close_table(blob, res_table);

    return 0;
error:
    free(base32);
    return -1;
}

static int r_orange_build_info(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
                               const struct orange_blob_field * args, struct orange_blob * blob) {

    const orange_blob_offset_t res_table = orange_blob_check_open_table(blob, "result", res_table, error);
    const orange_blob_offset_t package_table = orange_blob_check_open_table(blob, "package", package_table, error);
    orange_blob_check_put_string(blob, "name", g_orange_package_name, error);
    orange_blob_check_put_string(blob, "version", ORANGE_VERSION, error);
    orange_blob_check_put_string(blob, "description", g_orange_package_description, error);
    orange_blob_check_put_string(blob, "target", g_orange_package_target, error);
    orange_blob_check_put_string(blob, "target_arch", g_orange_package_arch, error);
    const orange_blob_offset_t features_table = orange_blob_check_open_table(blob, "features", features_table, error);
#ifdef ORANGE_WITH_LUA
    orange_blob_check_put_bool(blob, "lua", true, error);
#else
    orange_blob_check_put_bool(blob, "lua", false, error);
#endif
#ifdef ORANGE_WITH_UCODE
    orange_blob_check_put_bool(blob, "ucode", true, error);
#else
    orange_blob_check_put_bool(blob, "ucode", false, error);
#endif
#ifdef ORANGE_WITH_IWINFO
    orange_blob_check_put_bool(blob, "iwinfo", true, error);
#else
    orange_blob_check_put_bool(blob, "iwinfo", false, error);
#endif
#ifdef ORANGE_WITH_UBUS
    orange_blob_check_put_bool(blob, "ubus", true, error);
#else
    orange_blob_check_put_bool(blob, "ubus", false, error);
#endif
    orange_blob_close_table(blob, features_table);
    const orange_blob_offset_t maintainers_array = orange_blob_check_open_array(blob, "maintainers", maintainers_array, error);
    for (const struct orange_contact_info * maintainer = g_orange_package_maintainers;
            maintainer->name != NULL && maintainer->email != NULL; ++maintainer) {
        const orange_blob_offset_t maintainer_table = orange_blob_open_array(blob);
        if (maintainer_table == ORANGE_BLOB_INVALID_OFFSET) {
            goto error;
        }
        orange_blob_check_put_string(blob, "name", maintainer->name, error);
        orange_blob_check_put_string(blob, "email", maintainer->email, error);
        orange_blob_close_table(blob, maintainer_table);
    }
    orange_blob_close_array(blob, maintainers_array);
    const orange_blob_offset_t sec_contacts_array = orange_blob_check_open_array(blob, "security_contacts", maintainers_array, error);
    for (const struct orange_contact_info * sec_contact = g_orange_security_contacts;
        sec_contact->name != NULL && sec_contact->email != NULL; ++sec_contact) {
        const orange_blob_offset_t contact_table = orange_blob_open_array(blob);
        if (contact_table == ORANGE_BLOB_INVALID_OFFSET) {
            goto error;
        }
        orange_blob_check_put_string(blob, "name", sec_contact->name, error);
        orange_blob_check_put_string(blob, "email", sec_contact->email, error);
        orange_blob_close_table(blob, contact_table);
    }
    orange_blob_close_array(blob, sec_contacts_array);
    orange_blob_close_table(blob, package_table);
    orange_blob_close_table(blob, res_table);
    return 0;
error:
    return -1;
}

int orange_rpc_impl_publish_orange_api(struct orange_hashmap * method_map) {
    int ret = 0;
    ret |= orange_rpc_impl_publish_method(method_map, "/orange", "add_totp", r_orange_add_totp);
    ret |= orange_rpc_impl_publish_method(method_map, "/orange", "remove_totp", r_orange_remove_totp);
    ret |= orange_rpc_impl_publish_method(method_map, "/orange", "generate_totp_secret", r_orange_generate_totp_secret);
    ret |= orange_rpc_impl_publish_method(method_map, "/orange", "build_info", r_orange_build_info);
    return ret;
}