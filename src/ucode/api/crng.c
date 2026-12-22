//
// Created by Riley J. Theriault (she/her) on 12/12/26.
// Email: rileyjtheriault@gmail.com
//

#include "crng.h"

#include "ucode/orange_ucpolicy.h"
#include "internal.h"
#include "crypto/sha256.h"

#define REPEAT_16(x) { x(0) x(1) x(2) x(3) x(4) x(5) x(6) x(7) x(8) x(9) x(10) x(11) x(12) x(13) x(14) x(15) }

static uc_value_t * u_crng_alphanum(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "length", .type = UC_INTEGER, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED }
    };

    if (orange_ucpolicy_check_args("CRNG.alphanum", vm, nargs, policy, 1) != 0) {
        return NULL;
    }

    const int64_t length = ucv_int64_get(policy[0].value);
    if (length <= 0 || length > SIZE_MAX) {
        ERROR("Invalid length argument!");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Invalid length argument!");
        return NULL;
    }

    const char charset[] = "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789";
    const size_t charset_size = sizeof(charset) - 1;

    const uint8_t limit = 256 - (256 % charset_size);

    FILE * urandom = fopen("/dev/urandom", "rb");
    if (urandom == NULL) {
        ERROR("Failed to open /dev/urandom!");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to open /dev/urandom!");
        return NULL;
    }

    char * out_buf = malloc(length + 1);
    if (out_buf == NULL) {
        fclose(urandom);
        ERROR("Failed to allocate buffer!");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to allocate buffer!");
        return NULL;
    }

    size_t n = 0;
    uint8_t buf[16];
    while (n + sizeof(buf) < length) {
        if (fread(buf, 1, sizeof(buf), urandom) != sizeof(buf)) {
            fclose(urandom);
            sha256_explicit_bzero(out_buf, length);
            free(out_buf);
            ERROR("Failed to read from /dev/urandom!\n");
            uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to read from /dev/urandom!");
            return NULL;
        }
#define read_one(i) \
    if (buf[i] < limit) { \
        out_buf[n++] = charset[buf[i] % charset_size]; \
    }
        REPEAT_16(read_one);
#undef read_one
    }
    while (n < length) {
        uint8_t byte;
        if (fread(&byte, 1, 1, urandom) != 1) {
            fclose(urandom);
            sha256_explicit_bzero(out_buf, length);
            free(out_buf);
            ERROR("Failed to read from /dev/urandom!\n");
            uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to read from /dev/urandom!");
            return NULL;
        }
        if (byte < limit) {
            out_buf[n++] = charset[byte % charset_size];
        }
    }
    fclose(urandom);

    out_buf[length] = '\0';
    uc_value_t * str = ucv_string_new(out_buf);
    sha256_explicit_bzero(out_buf, length);
    free(out_buf);
    if (str == NULL) {
        ERROR("Failed to create new ucode string!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to create new ucode string!");
        return NULL;
    }

    return str;
}

static uc_value_t * u_crng_int(uc_vm_t * vm, const size_t nargs) {
    if (orange_ucpolicy_check_args("CRNG.int", vm, nargs, NULL, 0) != 0) {
        return NULL;
    }

    FILE * urandom = fopen("/dev/urandom", "rb");
    if (urandom == NULL) {
        ERROR("Failed to open /dev/urandom!");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to open /dev/urandom!");
        return NULL;
    }

    int64_t val;
    if (fread(&val, 1, sizeof(val), urandom) != sizeof(val)) {
        fclose(urandom);
        ERROR("Failed to read from /dev/urandom!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to read from /dev/urandom!");
        return NULL;
    }
    fclose(urandom);

    uc_value_t * uc_val = ucv_int64_new(val);
    sha256_explicit_bzero(&val, sizeof(val));
    if (uc_val == NULL) {
        ERROR("Failed to create new ucode integer!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to create new ucode integer!");
        return NULL;
    }

    return uc_val;
}

static uc_value_t * u_crng_hex(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "length", .type = UC_INTEGER, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED }
    };

    if (orange_ucpolicy_check_args("CRNG.hex", vm, nargs, policy, 1) != 0) {
        return NULL;
    }

    const int64_t length = ucv_int64_get(policy[0].value);
    if (length <= 0 || length > SIZE_MAX) {
        ERROR("Invalid length argument!");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Invalid length argument!");
        return NULL;
    }

    const char charset[] = "0123456789abcdef";
    FILE * urandom = fopen("/dev/urandom", "rb");
    if (urandom == NULL) {
        ERROR("Failed to open /dev/urandom!");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to open /dev/urandom!");
        return NULL;
    }

    char * out_buf = malloc(length + 1);
    if (out_buf == NULL) {
        fclose(urandom);
        ERROR("Failed to allocate buffer!");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to allocate buffer!");
        return NULL;
    }

    size_t n = 0;
    uint8_t buf[16];
    while (n + sizeof(buf) < length) {
        if (fread(buf, 1, sizeof(buf), urandom) != sizeof(buf)) {
            fclose(urandom);
            sha256_explicit_bzero(out_buf, length);
            free(out_buf);
            ERROR("Failed to read from /dev/urandom!\n");
            uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to read from /dev/urandom!");
            return NULL;
        }
#define read_one(i) \
    out_buf[n++] = charset[buf[i] & 0xf];

        REPEAT_16(read_one);
#undef read_one
    }
    while (n < length) {
        uint8_t byte;
        if (fread(&byte, 1, 1, urandom) != 1) {
            fclose(urandom);
            sha256_explicit_bzero(out_buf, length);
            free(out_buf);
            ERROR("Failed to read from /dev/urandom!\n");
            uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to read from /dev/urandom!");
            return NULL;
        }
        out_buf[n++] = charset[byte & 0xf];
    }
    fclose(urandom);

    out_buf[length] = '\0';
    uc_value_t * str = ucv_string_new(out_buf);
    sha256_explicit_bzero(out_buf, length);
    free(out_buf);
    if (str == NULL) {
        ERROR("Failed to create new ucode string!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Failed to create new ucode string!");
        return NULL;
    }

    return str;
}

void orange_ucode_publish_crng_api(uc_vm_t * vm) {
    uc_value_t * scope = uc_vm_scope_get(vm);
    if (ucv_type(scope) != UC_OBJECT) {
        ERROR("ucode scope is not an object!\n");
        return;
    }

    uc_value_t * crng_object = ucv_object_new(vm);
    if (crng_object == NULL) {
        ERROR("Failed to create new ucode object!\n");
        return;
    }

    ucv_object_add(crng_object, "alphanum", ucv_cfunction_new("alphanum", u_crng_alphanum));
    ucv_object_add(crng_object, "int", ucv_cfunction_new("int", u_crng_int));
    ucv_object_add(crng_object, "hex", ucv_cfunction_new("hex", u_crng_hex));

    ucv_object_add(scope, "CRNG", crng_object);
}
