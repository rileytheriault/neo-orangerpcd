/*
	Rewritten by Riley J. Theriault <rileyjtheriault@gmail.com> in 2026

	Copyright (C) 2016 Martin K. Schröder <mkschreder.uk@gmail.com>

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

#ifndef ORANGERPCD_INTERNAL_H
#define ORANGERPCD_INTERNAL_H

#include <stdio.h>
#include <stdint.h>
#include <syslog.h>
#include <pthread.h>

#include "config.h"
#include "logging.h"

#ifndef __FILE_NAME__
#include <string.h>
#define __FILE_NAME__ ((strrchr(__FILE__, '/') ? strrchr(__FILE__, '/') + 1 : __FILE__))
#endif

#if defined(ORANGE_LOGGING_ENABLED) && ORANGE_LOGGING_ENABLED
#define TRACE(...) \
	do { \
		if (g_orange_debug_level >= ORANGE_DBG_TRACE) { \
			orange_log_verbose(stdout, __FILE_NAME__, __FUNCTION__, __LINE__, "TRACE", __VA_ARGS__); \
			orange_syslog_verbose(LOG_DEBUG, __FILE_NAME__, __FUNCTION__, __LINE__, __VA_ARGS__); \
		} \
	} while (0)

#define DEBUG(...) \
	do { \
		if (g_orange_debug_level >= ORANGE_DBG_DEBUG) { \
			orange_log_verbose(stdout, __FILE_NAME__, __FUNCTION__, __LINE__, "DEBUG", __VA_ARGS__); \
			orange_syslog_verbose(LOG_DEBUG, __FILE_NAME__, __FUNCTION__, __LINE__, __VA_ARGS__); \
		} \
	} while (0)

#define INFO(...) \
	do { \
		if (g_orange_debug_level >= ORANGE_DBG_INFO) { \
			orange_log_verbose(stdout, __FILE_NAME__, __FUNCTION__, __LINE__, "INFO", __VA_ARGS__); \
			orange_syslog_verbose(LOG_INFO, __FILE_NAME__, __FUNCTION__, __LINE__, __VA_ARGS__); \
		} \
	} while (0)

#define ERROR(...) \
	do { \
		if (g_orange_debug_level >= ORANGE_DBG_IMPORTANT) { \
			orange_log_verbose(stderr, __FILE_NAME__, __FUNCTION__, __LINE__, "ERROR", __VA_ARGS__); \
			orange_syslog_verbose(LOG_ERR, __FILE_NAME__, __FUNCTION__, __LINE__, __VA_ARGS__); \
		} \
	} while (0)

#define LOG(...) \
	do { \
		if (g_orange_debug_level >= ORANGE_DBG_IMPORTANT) { \
			orange_log(stdout, __FUNCTION__, "LOG", __VA_ARGS__); \
			syslog(LOG_NOTICE, __FUNCTION__, __VA_ARGS__); \
		} \
	} while (0)
#else
#define TRACE(...) do { } while (0)
#define DEBUG(...) do { } while (0)
#define INFO(...) do { } while (0)
#define ERROR(...) do { } while (0)
#define LOG(...) do { } while (0)
#endif

#endif