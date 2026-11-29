//
// Created by Riley J. Theriault (she/her) on 11/16/26.
// Email: rileyjtheriault@gmail.com
//

#include "internal.h"

// ReSharper disable once CppUnusedIncludeDirective
#include <time.h>
#include <stdarg.h>
#include <sys/time.h>

void orange_log(FILE * stream, const char * function, const char * level, const char * fmt, ...) {
    struct timeval tv;
    gettimeofday(&tv, NULL);

    const struct tm * tm_info = localtime(&tv.tv_sec);

    if (tm_info != NULL) {
        char time_buf[64];
        strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M:%S", tm_info);

        fprintf(stream, "[%s.%03i] [%s] %s: ", time_buf, (int)(tv.tv_usec / 1000), level, function);
    } else {
        fprintf(stream, "[%s] %s: ", level, function);
    }

    va_list args;
    va_start(args, fmt);
    vfprintf(stream, fmt, args);
    va_end(args);
}
void orange_log_verbose(FILE * stream, const char * file, const char * function, const int line, const char * level, const char * fmt, ...) {
    struct timeval tv;
    gettimeofday(&tv, NULL);

    const struct tm * tm_info = localtime(&tv.tv_sec);

    if (tm_info != NULL) {
        char time_buf[64];
        strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M:%S", tm_info);

        fprintf(stream, "[%s.%03i] [%s:%i] [%s] %s: ", time_buf, (int)(tv.tv_usec / 1000), file, line, level, function);
    } else {
        fprintf(stream, "[%s:%i] [%s] %s: ", file, line, level, function);
    }

    va_list args;
    va_start(args, fmt);
    vfprintf(stream, fmt, args);
    va_end(args);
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