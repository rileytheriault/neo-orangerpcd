//
// Created by Riley J. Theriault (she/her) on 11/16/26.
// Email: rileyjtheriault@gmail.com
//

#include "logging.h"

// ReSharper disable once CppUnusedIncludeDirective
#include <time.h>
#include <stdarg.h>
#include <sys/time.h>
#include <inttypes.h>

#include <pthread.h>

int g_orange_debug_level = 0;

pthread_mutex_t g_console_mutex = PTHREAD_MUTEX_INITIALIZER;

void orange_log(FILE * stream, const char * function, const char * level, const char * fmt, ...) {
    if (stream == NULL || fmt == NULL) {
        return;
    }

    va_list args;

    struct timespec ts = { 0 };
    const int gettime_ret = clock_gettime(CLOCK_REALTIME, &ts);

    struct tm tm_info = { 0 };
    char time_buf[64] = { 0 };
    if (gettime_ret == 0 && localtime_r(&ts.tv_sec, &tm_info) != NULL) {
        const size_t strftime_ret = strftime(time_buf, sizeof(time_buf), "%d-%m-%Y %H:%M:%S", &tm_info);
        if (strftime_ret > 0 && strftime_ret < sizeof(time_buf)) {
            pthread_mutex_lock(&g_console_mutex);

            int64_t ms = (int64_t)(ts.tv_nsec) / 1000000ull;
            if (ms < 0) {
                ms = 0;
            }

            fprintf(stream, "[%s.%03" PRId64 "] [%s] %s: ", time_buf, ms, level, function);
            goto end;
        }
    }

    pthread_mutex_lock(&g_console_mutex);
    fprintf(stream, "[%s] %s: ", level, function);

end:
    va_start(args, fmt);
    vfprintf(stream, fmt, args);
    va_end(args);

    fflush(stream);
    pthread_mutex_unlock(&g_console_mutex);
}

void orange_log_verbose(FILE * stream, const char * file, const char * function, const int line, const char * level, const char * fmt, ...) {
    if (stream == NULL || fmt == NULL) {
        return;
    }

    va_list args;

    struct timespec ts = { 0 };
    const int gettime_ret = clock_gettime(CLOCK_REALTIME, &ts);

    struct tm tm_info = { 0 };
    char time_buf[64] = { 0 };
    if (gettime_ret == 0 && localtime_r(&ts.tv_sec, &tm_info) != NULL) {
        const size_t strftime_ret = strftime(time_buf, sizeof(time_buf), "%d-%m-%Y %H:%M:%S", &tm_info);
        if (strftime_ret > 0 && strftime_ret < sizeof(time_buf)) {
            pthread_mutex_lock(&g_console_mutex);

            int64_t ms = (int64_t)(ts.tv_nsec) / 1000000ull;
            if (ms < 0) {
                ms = 0;
            }

            fprintf(stream, "[%s.%03" PRId64 "] [%s:%i] [%s] %s: ", time_buf, ms, file, line, level, function);
            goto end;
        }
    }

    pthread_mutex_lock(&g_console_mutex);
    fprintf(stream, "[%s:%i] [%s] %s: ", file, line, level, function);

end:
    va_start(args, fmt);
    vfprintf(stream, fmt, args);
    va_end(args);

    pthread_mutex_unlock(&g_console_mutex);
}

void orange_syslog(const int32_t priority, const char * function, const char * fmt, ...) {
    va_list args;
    va_start(args, fmt);

    char buf[1024];
    const int snprintf_ret = snprintf(buf, sizeof(buf), "%s: %s", function, fmt);
    if (snprintf_ret < 0 || snprintf_ret >= sizeof(buf)) {
        return;
    }

    vsyslog(priority, fmt, args);
    va_end(args);
}

void orange_syslog_verbose(const int32_t priority, const char * file, const char * function, const int line, const char * fmt, ...) {
    va_list args;
    va_start(args, fmt);

    char verbose_fmt[1024];
    const int snprintf_ret = snprintf(verbose_fmt, sizeof(verbose_fmt), "[%s:%i] %s: %s", file, line, function, fmt);

    if (snprintf_ret < 0 || snprintf_ret >= sizeof(verbose_fmt)) {
        return;
    }

    vsyslog(priority, verbose_fmt, args);

    va_end(args);
}