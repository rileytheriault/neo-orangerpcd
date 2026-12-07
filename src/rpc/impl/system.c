//
// Created by Riley J. Theriault (she/her) on 12/4/26.
// Email: rileyjtheriault@gmail.com
//

#include "system.h"

#include <unistd.h>
#include <sys/reboot.h>

#include "orange_rpc_impl.h"

static int r_system_reboot(const struct orange_rpc_id * id, struct orange * ctx, struct orange_session * session,
                           const struct orange_blob_field * args, struct orange_blob * blob) {
    const pid_t pid = fork();
    if (pid < 0) {
        ERROR("Fork failed!\n");

        orange_blob_add_jsonrpc_error(blob, -1, "Fork failed!");
        return 1;
    }

    if (pid == 0) {
        sync();
        sleep(2);
        reboot(RB_AUTOBOOT);
        while (true) {

        }
    }

    return 0;
}

int orange_rpc_impl_publish_system_api(struct orange_hashmap * method_map) {
    int ret = 0;
    ret |= orange_rpc_impl_publish_method(method_map, "/system", "reboot", r_system_reboot);
    return ret;
}