//
// Created by Riley J. Theriault (she/her) on 12/2/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_SHARED_IWINFO_H
#define ORANGERPCD_SHARED_IWINFO_H

// ReSharper disable once CppUnusedIncludeDirective
#include "config.h"

#ifdef ORANGE_WITH_IWINFO

// ReSharper disable once CppUnusedIncludeDirective
#include <pthread.h>

extern pthread_mutex_t g_iwinfo_lock;

#endif

#endif //ORANGERPCD_SHARED_IWINFO_H
