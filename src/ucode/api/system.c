//
// Created by Riley J. Theriault (she/her) on 12/10/26.
// Email: rileyjtheriault@gmail.com
//

#include "system.h"

#include <unistd.h>
#include <sys/reboot.h>

#include "ucode/orange_ucpolicy.h"
#include "utils/internal.h"

static uc_value_t * u_system_reboot(uc_vm_t * vm, const size_t nargs) {
    if (orange_ucpolicy_check_args("SYSTEM.reboot", vm, nargs, NULL, 0) != 0) {
        return NULL;
    }

    const pid_t pid = fork();
    if (pid < 0) {
        ERROR("Fork failed!\n");
        uc_vm_raise_exception(vm, EXCEPTION_RUNTIME, "Fork failed!");
        return NULL;
    }

    if (pid == 0) {
        sync();
        sleep(2);
        reboot(RB_AUTOBOOT);
        while (true) {

        }
    }

    return ucv_boolean_new(true);
}

void orange_ucode_publish_system_api(uc_vm_t * vm) {
    uc_value_t * scope = uc_vm_scope_get(vm);
    if (ucv_type(scope) != UC_OBJECT) {
        ERROR("ucode scope is not an object!\n");
        return;
    }

    uc_value_t * system_object = ucv_object_new(vm);
    if (system_object == NULL) {
        ERROR("Failed to create new ucode object!\n");
        return;
    }

    ucv_object_add(system_object, "reboot", ucv_cfunction_new("reboot", u_system_reboot));

    ucv_object_add(scope, "SYSTEM", system_object);
}