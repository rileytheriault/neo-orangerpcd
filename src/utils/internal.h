/*
	JUCI Backend Websocket API Server

	Copyright (C) 2016 Martin K. Schröder <mkschreder.uk@gmail.com>

	Rewritten by Riley J. Theriault <rileyjtheriault@gmail.com> in 2026

	This program is free software: you can redistribute it and/or modify
	it under the terms of the GNU General Public License as published by
	the Free Software Foundation, either version 3 of the License, or
	(at your option) any later version. (Please read LICENSE file on special
	permission to include this software in signed images). 

	This program is distributed in the hope that it will be useful,
	but WITHOUT ANY WARRANTY; without even the implied warranty of
	MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
	GNU General Public License for more details.
*/

#pragma once

#include <stdint.h>
#include <syslog.h>
#include <sys/time.h>
#include <time.h>

#if defined(HAVE_LUA5_2_LUA_H)
#include <lua5.2/lua.h>
#include <lua5.2/lauxlib.h>
#include <lua5.2/lualib.h>
#elif defined(HAVE_LUA5_1_LUA_H)
#include <lua5.1/lua.h>
#include <lua5.1/lauxlib.h>
#include <lua5.1/lualib.h>
#elif defined(HAVE_LUA_H)
#include <lua.h>
#include <lauxlib.h>
#include <lualib.h>
#else
#error "Lua headers not found!"
#endif

#define JUCI_DBG_NONE 0
#define JUCI_DBG_INFO 1
#define JUCI_DBG_DEBUG 2
#define JUCI_DBG_TRACE 3

#define ORANGE_LOGGING_ENABLED 1

extern int orange_debug_level;

static void _orange_log(FILE * stream, const char * level, const char * fmt, ...) {
	struct timeval tv;
	gettimeofday(&tv, NULL);

	const struct tm * tm_info = localtime(&tv.tv_sec);

	if (tm_info != NULL) {
		char time_buf[64];
		strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M:%S", tm_info);

		fprintf(stream, "[%s.%03i] [%s] ", time_buf, (int)(tv.tv_usec / 1000), level);
	} else {
		fprintf(stream, "[%s] ", level);
	}

	va_list args;
	va_start(args, fmt);
	vfprintf(stream, fmt, args);
	va_end(args);
}

static void _orange_log_verbose(FILE * stream, const char * file, const int line, const char * level, const char * fmt, ...) {
	struct timeval tv;
	gettimeofday(&tv, NULL);

	const struct tm * tm_info = localtime(&tv.tv_sec);

	if (tm_info != NULL) {
		char time_buf[64];
		strftime(time_buf, sizeof(time_buf), "%Y-%m-%d %H:%M:%S", tm_info);

		fprintf(stream, "[%s.%03i] [%s:%i] [%s] ", time_buf, (int)(tv.tv_usec / 1000), file, line, level);
	} else {
		fprintf(stream, "[%s:%i] [%s] ", file, line, level);
	}

	va_list args;
	va_start(args, fmt);
	vfprintf(stream, fmt, args);
	va_end(args);
}

static void _orange_syslog(const int32_t priority, const char * fmt, ...) {
	va_list args;
	va_start(args, fmt);
	vsyslog(priority, fmt, args);
	va_end(args);
}

static void _orange_syslog_verbose(const int32_t priority, const char * file, const int line, const char * fmt, ...) {
	va_list args;
	va_start(args, fmt);

	char verbose_fmt[512];
	snprintf(verbose_fmt, sizeof(verbose_fmt), "[%s:%i] %s", file, line, fmt);

	vsyslog(priority, verbose_fmt, args);

	va_end(args);
}

#ifndef __FILE_NAME__
#define __FILE_NAME__ ((strrchr(__FILE__, '/') ? strrchr(__FILE__, '/') + 1 : __FILE__))
#endif

#if ORANGE_LOGGING_ENABLED
#define TRACE(...) \
	do { \
		if (orange_debug_level >= JUCI_DBG_TRACE) { \
			_orange_log_verbose(stdout, __FILE_NAME__, __LINE__, "TRACE", __VA_ARGS__); \
			_orange_syslog_verbose(LOG_DEBUG, __FILE_NAME__, __LINE__, __VA_ARGS__); \
		} \
	} while (false)

#define DEBUG(...) \
	do { \
		if (orange_debug_level >= JUCI_DBG_DEBUG) { \
			_orange_log_verbose(stdout, __FILE_NAME__, __LINE__, "DEBUG", __VA_ARGS__); \
			_orange_syslog_verbose(LOG_DEBUG, __FILE_NAME__, __LINE__, __VA_ARGS__); \
		} \
	} while (false)

#define INFO(...) \
	do { \
		if (orange_debug_level >= JUCI_DBG_INFO) { \
			_orange_log_verbose(stdout, __FILE_NAME__, __LINE__, "INFO", __VA_ARGS__); \
			_orange_syslog_verbose(LOG_INFO, __FILE_NAME__, __LINE__, __VA_ARGS__); \
		} \
	} while (false)

#define ERROR(...) \
	do { \
		_orange_log_verbose(stderr, __FILE_NAME__, __LINE__, "ERROR", __VA_ARGS__); \
		_orange_syslog_verbose(LOG_ERR, __FILE_NAME__, __LINE__, __VA_ARGS__); \
	} while (false)

#define LOG(...) \
	do { \
		_orange_log(stdout, "LOG", __VA_ARGS__); \
		syslog(LOG_NOTICE, __VA_ARGS__); \
	} while (false)
#else
#define TRACE(...) do { } while (false)
#define DEBUG(...) do { } while (false)
#define INFO(...) do { } while (false);
#define ERROR(...) do { } while (false)
#define LOG(...) do { } while (false);
#endif



