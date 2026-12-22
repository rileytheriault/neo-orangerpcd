//
// Created by Riley J. Theriault (she/her) on 12/20/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_ORANGE_USOCK_CLIENT_LOGGING_H
#define ORANGERPCD_ORANGE_USOCK_CLIENT_LOGGING_H

#include "config.h"
#include "logging.h"

static void orange_set_log_level(const int level) {
    orange_debug_level = level;
}

extern int _orange_syslog_enabled;

static void orange_enable_syslog() {
	_orange_syslog_enabled = 1;
}

static void orange_disable_syslog() {
	_orange_syslog_enabled = 0;
}

#ifndef __FILE_NAME__
#include <string.h>
#define __FILE_NAME__ ((strrchr(__FILE__, '/') ? strrchr(__FILE__, '/') + 1 : __FILE__))
#endif

#if defined(ORANGE_LOGGING_ENABLED) && ORANGE_LOGGING_ENABLED
#define TRACE(...) \
	do { \
		if (orange_debug_level >= ORANGE_DBG_TRACE) { \
			orange_log_verbose(stdout, __FILE_NAME__, __FUNCTION__, __LINE__, "TRACE", __VA_ARGS__); \
			if (_orange_syslog_enabled) { \
				orange_syslog_verbose(LOG_DEBUG, __FILE_NAME__, __FUNCTION__, __LINE__, __VA_ARGS__); \
			} \
		} \
	} while (0)

#define DEBUG(...) \
	do { \
		if (orange_debug_level >= ORANGE_DBG_DEBUG) { \
			orange_log_verbose(stdout, __FILE_NAME__, __FUNCTION__, __LINE__, "DEBUG", __VA_ARGS__); \
			if (_orange_syslog_enabled) { \
				orange_syslog_verbose(LOG_DEBUG, __FILE_NAME__, __FUNCTION__, __LINE__, __VA_ARGS__); \
			} \
		} \
	} while (0)

#define INFO(...) \
	do { \
		if (orange_debug_level >= ORANGE_DBG_INFO) { \
			orange_log_verbose(stdout, __FILE_NAME__, __FUNCTION__, __LINE__, "INFO", __VA_ARGS__); \
			if (_orange_syslog_enabled) { \
				orange_syslog_verbose(LOG_INFO, __FILE_NAME__, __FUNCTION__, __LINE__, __VA_ARGS__); \
			} \
		} \
	} while (0)

#define ERROR(...) \
	do { \
		if (orange_debug_level >= ORANGE_DBG_IMPORTANT) { \
			orange_log_verbose(stderr, __FILE_NAME__, __FUNCTION__, __LINE__, "ERROR", __VA_ARGS__); \
			if (_orange_syslog_enabled) { \
				orange_syslog_verbose(LOG_ERR, __FILE_NAME__, __FUNCTION__, __LINE__, __VA_ARGS__); \
			} \
		} \
	} while (0)

#define LOG(...) \
	do { \
		if (orange_debug_level >= ORANGE_DBG_IMPORTANT) { \
			orange_log(stdout, __FUNCTION__, "LOG", __VA_ARGS__); \
			if (_orange_syslog_enabled) { \
				syslog(LOG_NOTICE, __FUNCTION__, __VA_ARGS__); \
			} \
		} \
	} while (0)
#else
#define TRACE(...) do { } while (0)
#define DEBUG(...) do { } while (0)
#define INFO(...) do { } while (0)
#define ERROR(...) do { } while (0)
#define LOG(...) do { } while (0)
#endif


#endif //ORANGERPCD_ORANGE_USOCK_CLIENT_LOGGING_H
