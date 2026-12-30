//
// Created by Riley J. Theriault (she/her) on 12/20/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_LOGGING_H
#define ORANGERPCD_LOGGING_H

#define ORANGE_DBG_QUIET -1
#define ORANGE_DBG_IMPORTANT 0
#define ORANGE_DBG_INFO 1
#define ORANGE_DBG_DEBUG 2
#define ORANGE_DBG_TRACE 3

#include <stdio.h>
#include <stdint.h>
// ReSharper disable once CppUnusedIncludeDirective
#include <syslog.h>
#include <pthread.h>

extern int g_orange_debug_level;

extern pthread_mutex_t g_console_mutex;

void orange_log(FILE * stream, const char * function, const char * level, const char * fmt, ...);
void orange_log_verbose(FILE * stream, const char * file, const char * function, int line, const char * level, const char * fmt, ...);
void orange_syslog(int32_t priority, const char * function, const char * fmt, ...);
void orange_syslog_verbose(int32_t priority, const char * file, const char * function, int line, const char * fmt, ...);

#endif //ORANGERPCD_LOGGING_H
