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

#include "blobpack/orange_blob.h"

extern pthread_mutex_t g_iwinfo_lock;

int orange_iwinfo_devices(struct orange_blob * blob);
int orange_iwinfo_info(const char * ifname, struct orange_blob * blob);
int orange_iwinfo_scan(const char * ifname, struct orange_blob * blob);
int orange_iwinfo_assoclist(const char * ifname, const char * mac, struct orange_blob * blob);
int orange_iwinfo_freqlist(const char * ifname, struct orange_blob * blob);
int orange_iwinfo_txpowerlist(const char * ifname, struct orange_blob * blob);
int orange_iwinfo_countrylist(const char * ifname, struct orange_blob * blob);
int orange_iwinfo_survey(const char * ifname, struct orange_blob * blob);


#endif

#endif //ORANGERPCD_SHARED_IWINFO_H
