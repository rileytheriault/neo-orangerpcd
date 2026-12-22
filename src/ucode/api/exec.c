//
// Created by Riley J. Theriault (she/her) on 12/7/26.
// Email: rileyjtheriault@gmail.com
//

#include "exec.h"
#include "shared/exec.h"

#include <ucode/lib.h>

#include "blobpack/orange_blob.h"

#include "ucode/orange_ucode.h"
#include "ucode/orange_ucpolicy.h"

#include "internal.h"
#include "../../../include/crypto/sha256.h"

static uc_value_t * u_exec_run(uc_vm_t * vm, const size_t nargs) {
    struct orange_ucpolicy policy[] = {
        { .name = "path", .type = UC_STRING, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED },
        { .name = "argv", .type = UC_ARRAY, .value = NULL, .flags = ORANGE_UCPOLICY_REQUIRED }
    };

    if (orange_ucpolicy_check_args("EXEC.run", vm, nargs, policy, 2) != 0) {
        return NULL;
    }

    const char * path = ucv_string_get(policy[0].value);

    struct orange_blob argv_blob = { 0 };
    if (orange_blob_init(&argv_blob, 0) != 0) {
        ERROR("Failed to initialize blob buffer!\n");
        return NULL;
    }

    if (orange_ucode_ucv_to_blob(policy[1].value, &argv_blob)) {
        ERROR("Failed to put args into blob array!\n");
        orange_blob_free(&argv_blob);
        return NULL;
    }

    const struct orange_blob_field * argv_array = orange_blob_field_first_child(orange_blob_head(&argv_blob));

    int argc = 0;
    const struct orange_blob_field * arg = NULL;

    orange_blob_field_for_each_child(argv_array, arg) {
        if (orange_blob_field_type(arg) != ORANGE_BLOB_FIELD_STRING) {
            ERROR("Arguments must be strings!\n");
            orange_blob_free(&argv_blob);
            return NULL;
        }

        argc++;
    }

    char ** argv = calloc(argc + 2, sizeof(char *));
    if (argv == NULL) {
        ERROR("Failed to allocate argument list!\n");
        orange_blob_free(&argv_blob);
        return NULL;
    }

    int i = 0;
    orange_blob_field_for_each_child(argv_array, arg) {
        argv[i] = (char *)(orange_blob_field_get_string(arg));
        i++;
    }
    argv[i] = NULL;

    char * const envp[] = {
        "PATH=/usr/bin:/bin:/usr/sbin:/sbin",
        NULL
    };

    char stdout_buf[ORANGE_EXEC_STDOUT_MAX];
    char stderr_buf[ORANGE_EXEC_STDERR_MAX];
    stdout_buf[0] = '\0';
    stderr_buf[0] = '\0';

    const int exit_code = orange_exec(path, argv, (char * const *)(envp), stdout_buf,
        sizeof(stdout_buf), stderr_buf, sizeof(stderr_buf));

    free(argv);
    orange_blob_free(&argv_blob);

    if (exit_code < 0) {
        ERROR("Failed to run executable: %s!\n", path);
        return NULL;
    }

    uc_value_t * res_table = ucv_object_new(vm);
    if (res_table == NULL) {
        return NULL;
    }

    ucv_object_add(res_table, "status", ucv_int64_new(exit_code));
    ucv_object_add(res_table, "stdout", ucv_string_new(stdout_buf));
    ucv_object_add(res_table, "stderr", ucv_string_new(stderr_buf));

    sha256_explicit_bzero(stdout_buf, sizeof(stdout_buf));
    sha256_explicit_bzero(stderr_buf, sizeof(stderr_buf));

    return res_table;
}

void orange_ucode_publish_exec_api(uc_vm_t * vm) {
    uc_value_t * scope = uc_vm_scope_get(vm);
    if (ucv_type(scope) != UC_OBJECT) {
        ERROR("ucode scope is not an object!\n");
        return;
    }

    uc_value_t * exec_object = ucv_object_new(vm);
    if (exec_object == NULL) {
        ERROR("Failed to create new ucode object!\n");
        return;
    }

    ucv_object_add(exec_object, "run", ucv_cfunction_new("run", u_exec_run));

    ucv_object_add(scope, "EXEC", exec_object);
}