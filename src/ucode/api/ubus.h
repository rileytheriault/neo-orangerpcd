//
// Created by Riley J. Theriault (she/her) on 12/10/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_UBUS_H
#define ORANGERPCD_UBUS_H

#ifdef ORANGE_WITH_UBUS

#include <ucode/vm.h>

#ifndef UBUS_TIMEOUT
#define UBUS_TIMEOUT 5000
#endif

void orange_ucode_publish_ubus_api(uc_vm_t * vm);

#endif

#endif //ORANGERPCD_UBUS_H
