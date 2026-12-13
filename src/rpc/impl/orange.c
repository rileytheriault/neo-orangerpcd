//
// Created by Riley J. Theriault (she/her) on 12/12/26.
// Email: rileyjtheriault@gmail.com
//

#include "orange.h"

#include "orange_rpc_impl.h"
#include "shared/uci.h"
#include "utils/crypto/sha256.h"

static int r_orange_add_totp(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
                             const struct orange_blob_field * args, struct orange_blob * blob) {
    struct orange_blob_policy policy[] = {
        { .name = "username", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true },
        { .name = "secret", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .required = true },
        { .name = "time_step", .type = ORANGE_BLOB_FIELD_INT32, .value = NULL, .required = false }
    };

    if (orange_blob_field_parse_table_values(args, policy, 3) != 0) {
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
        return 1;
    }

    const char * username = orange_blob_field_get_string(policy[0].value);
    const char * secret = orange_blob_field_get_string(policy[1].value);
    const int32_t time_step = policy[2].value != NULL ? (int32_t)(orange_blob_field_get_int(policy[2].value)) : 30;

    for (const char * c = secret; *c != '\0'; ++c) {
        if (*c >= 'A' && *c <= 'Z') {
            continue;
        }
        if (*c >= 'a' && *c <= 'z') {
            continue;
        }
        if (*c >= '2' && *c <= '7') {
            continue;
        }
        if (*c == ' ' || *c == '=') {
            continue;
        }
        orange_blob_add_jsonrpc_error(blob, -1, "TOTP secret must be base 32 encoded value!\n");
        return 1;
    }

    const struct orange_string username_str = { .ptr = (char *)(username), .len = orange_blob_field_data_length(policy[0].value) - 1 };

    pthread_mutex_lock(&ctx->lock);

    size_t user_idx = 0;
    if (orange_hashmap_find(&ctx->users, &username_str, &user_idx) != 0) {
        pthread_mutex_unlock(&ctx->lock);
        orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_USER_NOT_FOUND);
        return 1;
    }

    struct orange_blob uci_modifications = { 0 };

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

    const orange_blob_offset_t config_table = orange_blob_open_table(&uci_modifications);
    orange_blob_put_field(&uci_modifications, policy[0].value);
    const orange_blob_offset_t section_table = orange_blob_open_table(&uci_modifications);
    orange_blob_put_string(&uci_modifications, "totp_enabled");
    orange_blob_put_string(&uci_modifications, "1");
    orange_blob_put_string(&uci_modifications, "totp_time_step");
    char time_step_str[16];
    const int snprintf_ret = snprintf(time_step_str, sizeof(time_step_str), "%u", time_step);
    if (snprintf_ret < 0 || snprintf_ret >= sizeof(time_step_str)) {
        ERROR("Failed to format timestamp!\n");
        orange_blob_free(&uci_modifications);
        pthread_mutex_unlock(&user->lock);
        pthread_mutex_unlock(&ctx->lock);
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
    if (ret > 0) {
        ERROR("No uci access to the 'orange' uci config! Can't set totp!\n");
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

    if (orange_uci_commit("orange", true, session) != 0) {
        ERROR("Failed to commit uci config!\n");
        orange_blob_free(&uci_modifications);
        pthread_mutex_unlock(&ctx->lock);
        return -1;
    }

    pthread_mutex_lock(&user->lock);

    user->has_totp = true;
    user->totp_time_step = time_step;
    if (user->totp_secret.ptr != NULL) {
        sha256_explicit_bzero(user->totp_secret.ptr, user->totp_secret.len);
        free(user->totp_secret.ptr);
        user->totp_secret.ptr = NULL;
    }
    user->totp_secret.ptr = strdup(secret);
    if (user->totp_secret.ptr == NULL) {
        ERROR("Failed to strdup totp secret!\n");
        return -1;
    }
    user->totp_secret.len = orange_blob_field_data_length(policy[1].value) - 1;

    pthread_mutex_unlock(&user->lock);
    pthread_mutex_unlock(&ctx->lock);

    orange_blob_put_string(blob, "result");
    const orange_blob_offset_t res_table = orange_blob_open_table(blob);
    orange_blob_put_string(blob, "success");
    orange_blob_put_bool(blob, true);
    orange_blob_close_table(blob, res_table);

    return 0;
bad_access:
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
    pthread_mutex_lock(&user->lock);

    struct orange_blob uci_modifications = { 0 };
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
            pthread_mutex_unlock(&user->lock);
            pthread_mutex_unlock(&ctx->lock);
            return -1;
        }

        if (ret < 0) {
            orange_blob_free(&uci_modifications);
            pthread_mutex_unlock(&user->lock);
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
            pthread_mutex_unlock(&user->lock);
            pthread_mutex_unlock(&ctx->lock);
            return -1;
        }

        if (ret < 0) {
            ERROR("Failed to modify uci config!\n");
            orange_blob_free(&uci_modifications);
            pthread_mutex_unlock(&user->lock);
            pthread_mutex_unlock(&ctx->lock);
            return -1;
        }
    }

    if (orange_uci_commit("orange", true, session) != 0) {
        ERROR("Failed to commit uci config!\n");
        orange_blob_free(&uci_modifications);
        pthread_mutex_unlock(&user->lock);
        pthread_mutex_unlock(&ctx->lock);
        return -1;
    }

    orange_blob_free(&uci_modifications);

    user->has_totp = false;
    user->totp_time_step = 0;
    if (user->totp_secret.ptr != NULL) {
        sha256_explicit_bzero(user->totp_secret.ptr, user->totp_secret.len);
        free(user->totp_secret.ptr);
        user->totp_secret.ptr = NULL;
    }
    user->totp_secret.len = 0;

    pthread_mutex_unlock(&user->lock);
    pthread_mutex_unlock(&ctx->lock);

    orange_blob_put_string(blob, "result");
    const orange_blob_offset_t res_table = orange_blob_open_table(blob);
    orange_blob_put_string(blob, "success");
    orange_blob_put_bool(blob, true);
    orange_blob_close_table(blob, res_table);

    return 0;
bad_access:
    pthread_mutex_unlock(&ctx->lock);
    orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_ACCESS_DENIED);
    return 1;
}

int orange_rpc_impl_publish_orange_api(struct orange_hashmap * method_map) {
    int ret = 0;
    ret |= orange_rpc_impl_publish_method(method_map, "/orange", "add_totp", r_orange_add_totp);
    ret |= orange_rpc_impl_publish_method(method_map, "/orange", "remove_totp", r_orange_remove_totp);
    return ret;
}