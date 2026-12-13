//
// Created by Riley J. Theriault (she/her) on 12/12/26.
// Email: rileyjtheriault@gmail.com
//

#include "hash.h"

#include <string.h>

#include "ucode/orange_ucpolicy.h"
#include "utils/internal.h"

#include "utils/crypto/md5.h"
#include "utils/crypto/sha1.h"
#include "utils/crypto/sha256.h"
#include "utils/crypto/hmac_sha1.h"
#include "utils/crypto/hmac_sha256.h"

static uc_value_t * u_hash_md5(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "input", .type = UC_STRING, .flags = ORANGE_UCPOLICY_REQUIRED }
    };
    
    if (orange_ucpolicy_check_args("HASH.md5", vm, nargs, policy, 1) != 0) {
        return NULL;
    }
    
    const char * input = ucv_string_get(policy[0].value);
    
    struct md5_context context;
    md5_init(&context);
    md5_update(&context, input, strlen(input));

    uint8_t digest[MD5_HASH_SIZE];
    md5_digest(&context, digest);

    char hash[sizeof(digest) * 2 + 1];
    for (size_t i = 0; i < sizeof(digest); ++i) {
        snprintf(hash + (i << 1), 3, "%02x", digest[i]);
    }
    md5_explicit_bzero(digest, sizeof(digest));
    
    uc_value_t * val = ucv_string_new(hash);
    md5_explicit_bzero(hash, sizeof(hash));
    return val;
}

static uc_value_t * u_hash_sha1(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "input", .type = UC_STRING, .flags = ORANGE_UCPOLICY_REQUIRED }
    };
    
    if (orange_ucpolicy_check_args("HASH.sha1", vm, nargs, policy, 1) != 0) {
        return NULL;
    }
    
    const char * input = ucv_string_get(policy[0].value);
    
    struct sha1_context context;
    sha1_init(&context);
    sha1_update(&context, input, strlen(input));

    uint8_t digest[SHA1_HASH_SIZE];
    sha1_digest(&context, digest);

    char hash[sizeof(digest) * 2 + 1];
    for (size_t i = 0; i < sizeof(digest); ++i) {
        snprintf(hash + (i << 1), 3, "%02x", digest[i]);
    }
    sha1_explicit_bzero(digest, sizeof(digest));
    
    uc_value_t * val = ucv_string_new(hash);
    sha1_explicit_bzero(hash, sizeof(hash));
    return val;
}

static uc_value_t * u_hash_sha256(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "input", .type = UC_STRING, .flags = ORANGE_UCPOLICY_REQUIRED }
    };
    
    if (orange_ucpolicy_check_args("HASH.sha256", vm, nargs, policy, 1) != 0) {
        return NULL;
    }
    
    const char * input = ucv_string_get(policy[0].value);
    
    struct sha256_context context;
    sha256_init(&context);
    sha256_update(&context, input, strlen(input));

    uint8_t digest[SHA256_HASH_SIZE];
    sha256_digest(&context, digest);

    char hash[sizeof(digest) * 2 + 1];
    for (size_t i = 0; i < sizeof(digest); ++i) {
        snprintf(hash + (i << 1), 3, "%02x", digest[i]);
    }
    sha256_explicit_bzero(digest, sizeof(digest));
    
    uc_value_t * val = ucv_string_new(hash);
    sha256_explicit_bzero(hash, sizeof(hash));
    return val;
}

static uc_value_t * u_hmac_sha1(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "key", .type = UC_STRING, .flags = ORANGE_UCPOLICY_REQUIRED },
        { .name = "message", .type = UC_STRING, .flags = ORANGE_UCPOLICY_REQUIRED }
    };
    
    if (orange_ucpolicy_check_args("HMAC.sha1", vm, nargs, policy, 2) != 0) {
        return NULL;
    }
    
    const char * key = ucv_string_get(policy[0].value);
    const char * message = ucv_string_get(policy[1].value);
    
    struct hmac_sha1_context context;
    hmac_sha1_init(&context, key, strlen(key));
    hmac_sha1_update(&context, message, strlen(message));

    uint8_t digest[SHA1_HASH_SIZE];
    hmac_sha1_digest(&context, digest);

    char hash[sizeof(digest) * 2 + 1];
    for (size_t i = 0; i < sizeof(digest); ++i) {
        snprintf(hash + (i << 1), 3, "%02x", digest[i]);
    }
    sha1_explicit_bzero(digest, sizeof(digest));
    
    uc_value_t * val = ucv_string_new(hash);
    sha1_explicit_bzero(hash, sizeof(hash));
    return val;
}

static uc_value_t * u_hmac_sha256(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "key", .type = UC_STRING, .flags = ORANGE_UCPOLICY_REQUIRED },
        { .name = "message", .type = UC_STRING, .flags = ORANGE_UCPOLICY_REQUIRED }
    };
    
    if (orange_ucpolicy_check_args("HMAC.sha256", vm, nargs, policy, 2) != 0) {
        return NULL;
    }
    
    const char * key = ucv_string_get(policy[0].value);
    const char * message = ucv_string_get(policy[1].value);
    
    struct hmac_sha256_context context;
    hmac_sha256_init(&context, key, strlen(key));
    hmac_sha256_update(&context, message, strlen(message));

    uint8_t digest[SHA256_HASH_SIZE];
    hmac_sha256_digest(&context, digest);

    char hash[sizeof(digest) * 2 + 1];
    for (size_t i = 0; i < sizeof(digest); ++i) {
        snprintf(hash + (i << 1), 3, "%02x", digest[i]);
    }
    sha256_explicit_bzero(digest, sizeof(digest));
    
    uc_value_t * val = ucv_string_new(hash);
    sha256_explicit_bzero(hash, sizeof(hash));
    return val;
}

void orange_ucode_publish_hash_api(uc_vm_t * vm) {
    uc_value_t * scope = uc_vm_scope_get(vm);
    if (ucv_type(scope) != UC_OBJECT) {
        ERROR("ucode scope is not an object!\n");
        return;
    }

    uc_value_t * hash_object = ucv_object_new(vm);
    if (hash_object == NULL) {
        ERROR("Failed to create new ucode object!\n");
        return;
    }

    ucv_object_add(hash_object, "md5", ucv_cfunction_new("md5", u_hash_md5));
    ucv_object_add(hash_object, "sha1", ucv_cfunction_new("sha1", u_hash_sha1));
    ucv_object_add(hash_object, "sha256", ucv_cfunction_new("sha256", u_hash_sha256));

    ucv_object_add(scope, "HASH", hash_object);

    uc_value_t * hmac_object = ucv_object_new(vm);
    if (hmac_object == NULL) {
        ERROR("Failed to create new ucode object!\n");
        return;
    }

    ucv_object_add(hmac_object, "sha1", ucv_cfunction_new("sha1", u_hmac_sha1));
    ucv_object_add(hmac_object, "sha256", ucv_cfunction_new("sha256", u_hmac_sha256));

    ucv_object_add(scope, "HMAC", hmac_object);
}