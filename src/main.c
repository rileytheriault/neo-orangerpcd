/** :ms-top-comment
*
* REWRITTEN BY: Riley J. Theriault (she/her) in 2026
* EMAIL: rileyjtheriault@gmail.com
*
*          Copyright (C) 2014-2019 Martin Schröder. All rights reserved.
*
* Permission is hereby granted, free of charge, to any person obtaining a copy of
* this software and associated documentation files (the "Software"), to deal in
* the Software without restriction, including without limitation the rights to
* use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
* the Software, and to permit persons to whom the Software is furnished to do so,
* subject to the following conditions:
*
* The above copyright notice and this text, in full, shall be included in all
* copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
* FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
* COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
* IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
* CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
**/

#define _GNU_SOURCE

#include <errno.h>
#include <getopt.h>
#include <time.h>
#include <stdio.h>
#include <unistd.h>
#include <signal.h>
#include <sys/stat.h>
#include <arpa/inet.h>

#include "internal/orange_usock_server.h"
#include "rpc/orange.h"
#include "rpc/orange_rpc.h"
#include "internal.h"
#include "websocket/orange_ws_server.h"

#ifdef ORANGE_BUILD_STATIC
#include "utils/platform/dl_stubs.h"
#endif

static const char default_listen_proto[] = "ws";
static const char default_listen_ip[] = "192.168.1.1";
static const unsigned int default_listen_port = 80;

static const char default_acl_dir[] = "/usr/share/orange/acl.d/";
static const char default_plugin_dir[] = "/usr/share/orange/plugin.d/";

static const char default_socket_path[] = ORANGE_SOCKET_PATH;

static const size_t default_num_workers = 3;
static const size_t min_num_workers = 1;
static const size_t max_num_workers = 50;

static pthread_mutex_t runlock;
static pthread_cond_t runcond;

int orange_debug_level = 0;

static void handle_sigint(int sig) {
	DEBUG("Interrupted!\n");
	pthread_mutex_lock(&runlock);
	pthread_cond_signal(&runcond);
	pthread_mutex_unlock(&runlock); 
}

static void print_usage(const char * executable_name) {
	fprintf(stderr,
		"Usage: %s [<options>]\n"
		"Options:\n"
		"  -a, --acl-dir <path>\n"
		"         Directory to load acls from. Default: %s\n"
		"  -p, --plugin-dir <path>\n"
		"         Directory to load plugins from. Default: %s\n"
		"  -l, --listen-url <url>\n"
		"         Interface and port to listen on formatted as a url. Default: %s://%s:%u\n"
		"         Accepted formats:\n"
		"             - [proto://]ip[:port]\n"
		"             - [proto://]:port\n"
		"  -s, --socket-path <path>\n"
		"         Path to server UNIX socket to listen on. Default: %s\n"
		"  -t, --threads <num workers>\n"
		"         Number of RPC threads in worker thread pool. Default: %zu, Min: %zu, Max: %zu\n"
		"  -V, --version\n"
		"         Get build version.\n"
		"  -v, --verbose\n"
		"         Increase logging verbosity level by 1. Default: %i\n"
		"  -q, --quiet\n"
		"         Disable logging by setting verbosity to -1.\n"
		"  -h, --help\n"
		"         Display this message and exit.\n"
		"\n"
		"Supported logging verbosity levels:\n"
		"  |     Level     |     Name     |     Description                        |\n"
		"  |---------------|--------------|----------------------------------------|\n"
		"  |      -1       |     Quiet    |     No logging                         |\n"
		"  |       0       |   Important  |     Only errors and important logs     |\n"
		"  |       1       |     Info     |     Additional information logged      |\n"
		"  |       2       |     Debug    |     Verbose debug logging              |\n"
		"  |       3       |     Trace    |     Trace logging                      |\n"
		"\n", executable_name,
		default_acl_dir,
		default_plugin_dir,
		default_listen_proto, default_listen_ip, default_listen_port,
		default_socket_path,
		default_num_workers, min_num_workers, max_num_workers,
		orange_debug_level);
}

static bool check_proto(const char * proto) {
	const size_t proto_len = strlen(proto);
	if (proto_len == 2 && strcmp(proto, "ws") == 0) return true;
	if (proto_len == 3 && strcmp(proto, "wss") == 0) return true;
	if (proto_len == 4 && strcmp(proto, "http") == 0) return true;
	if (proto_len == 5 && strcmp(proto, "https") == 0) return true;
	return false;
}

static int parse_listen_url(const char * url, struct orange_server_config * ws_config) {
	struct sockaddr_in sa;

	if (sscanf(url, "%5[a-z]://%15[0-9.]:%u", ws_config->proto, ws_config->ip, &ws_config->port) == 3) {
		if (!check_proto(ws_config->proto)) goto invalid_proto;
		goto check_ip_and_port;
	}
	if (sscanf(url, "%5[a-z]://%15[0-9.]", ws_config->proto, ws_config->ip) == 2) {
		if (!check_proto(ws_config->proto)) goto invalid_proto;
		ws_config->port = default_listen_port;
		goto check_ip;
	}
	if (sscanf(url, "%5[a-z]://:%u", ws_config->proto, &ws_config->port) == 2) {
		if (!check_proto(ws_config->proto)) goto invalid_proto;
		memcpy(ws_config->ip, default_listen_ip, sizeof(default_listen_ip));
		goto check_port;
	}
	memcpy(ws_config->proto, default_listen_proto, sizeof(default_listen_proto));
	if (sscanf(url, "%15[0-9.]:%u", ws_config->ip, &ws_config->port) == 2) {
		goto check_ip_and_port;
	}
	if (sscanf(url, "%15[0-9.]", ws_config->ip) == 1) {
		ws_config->port = default_listen_port;
		goto check_ip;
	}
	memcpy(ws_config->ip, default_listen_ip, sizeof(default_listen_ip));
	if (sscanf(url, ":%u", &ws_config->port) == 1) {
		goto check_port;
	}

	ERROR("Failed to parse listen url!\n");
	return -1;
invalid_proto:
	ERROR("Invalid protocol!\n");
	return -1;
check_ip_and_port:
	if (ws_config->port < 1 || ws_config->port > 65535) {
		ERROR("Invalid port! Expected 1-65535.\n");
		return -1;
	}
check_ip:
	if (inet_pton(AF_INET, ws_config->ip, &sa.sin_addr) != 1) {
		ERROR("Failed to parse IP address!\n");
		return -1;
	}
	return 0;
check_port:
	if (ws_config->port < 1 || ws_config->port > 65535) {
		ERROR("Invalid port! Expected 1-65535.\n");
		return -1;
	}
	return 0;
}

int main(const int argc, char ** argv) {
	pthread_mutex_init(&runlock, NULL);
	pthread_cond_init(&runcond, NULL);

	const char * executable_name = argv[0];

	const struct option options[] = {
		{ .name = "acl-dir", .has_arg = required_argument, .flag = NULL, .val = 'a' },
		{ .name = "plugin-dir", .has_arg = required_argument, .flag = NULL, .val = 'p' },
		{ .name = "listen-url", .has_arg = required_argument, .flag = NULL, .val = 'l' },
		{ .name = "socket-path", .has_arg = required_argument, .flag = NULL, .val = 's' },
		{ .name = "threads", .has_arg = required_argument, .flag = NULL, .val = 't' },
		{ .name = "version", .has_arg = no_argument, .flag = NULL, .val = 'V' },
		{ .name = "verbose", .has_arg = no_argument, .flag = NULL, .val = 'v' },
		{ .name = "quiet", .has_arg = no_argument, .flag = NULL, .val = 'q' },
		{ .name = "help", .has_arg = no_argument, .flag = NULL, .val = 'h' },
		{ 0 }
	};

	struct orange_server_config lws_config = { 0 };
	memcpy(lws_config.proto, default_listen_proto, sizeof(default_listen_proto));
	memcpy(lws_config.ip, default_listen_ip, sizeof(default_listen_ip));
	lws_config.port = default_listen_port;

	struct orange_rpc_config rpc_config;
	rpc_config.acl_path = default_acl_dir;
	rpc_config.plugin_path = default_plugin_dir;
	rpc_config.num_threads = default_num_workers;

	const char * socket_path = default_socket_path;

	int c;
	while ((c = getopt_long(argc, argv, "a:p:l:s:t:Vvqh", options, NULL)) != -1) {
		switch(c) {
			case 'a': {
				rpc_config.acl_path = optarg;
				break;
			}
			case 'p': {
				rpc_config.plugin_path = optarg;
				break;
			}
			case 'l': {
				if (parse_listen_url(optarg, &lws_config) != 0) {
					print_usage(executable_name);
					return 1;
				}
				break;
			}
			case 's': {
				socket_path = optarg;
				break;
			}
			case 't': {
				errno = 0;
				char * end;
				const long l = strtol(optarg, &end, 10);
				if (errno == ERANGE || optarg == end || l < (long)(min_num_workers) || l > (long)(max_num_workers)) {
					print_usage(executable_name);
					return 1;
				}
				rpc_config.num_threads = (size_t)(l);
				break;
			}
			case 'V': {
				fprintf(stdout, "neo-orangerpcd version %s\n"
					"\n", ORANGE_VERSION);
				return 0;
			}
			case 'v': {
				orange_debug_level++;
				break;
			}
			case 'q': {
				orange_debug_level = -1;
				break;
			}
			case 'h': {
				print_usage(executable_name);
				return 0;
			}
			default: {
				print_usage(executable_name);
				return 1;
			}
		}
	}

	struct stat st = { 0 };
	if (stat(rpc_config.acl_path, &st) != 0) {
		ERROR("Failed to get permissions for acl directory: %s!\n", rpc_config.acl_path);
		return 1;
	}
	if ((st.st_mode & 0777) != 0700) {
		ERROR("Acl directory %s must have 0700 permissions!\n", rpc_config.acl_path);
		return 1;
	}

	if (stat(rpc_config.plugin_path, &st) != 0) {
		ERROR("Failed to get permissions for plugin directory: %s!\n", rpc_config.acl_path);
		return 1;
	}
	if ((st.st_mode & 0777) != 0700) {
		ERROR("Plugin directory %s must have 0700 permissions!\n", rpc_config.acl_path);
		return 1;
	}

	LOG("neo-orangerpcd - Version %s\n", ORANGE_VERSION);
	LOG("JSON-RPC over websocket server for OpenWrt\n");
	LOG("Rewrite Author & Current Maintainer: Riley Theriault <rileyjtheriault@gmail.com> (Copyright (c) 2026)\n");
	LOG("Original Author: Martin Schröder <mkschreder.uk@gmail.com> (Copyright (c) 2016)\n");

	setlogmask(LOG_UPTO(LOG_INFO));
	openlog("neo-orangerpcd", LOG_CONS | LOG_PID | LOG_NDELAY, LOG_LOCAL1);
	
    orange_server_t server = orange_ws_server_new();
	if (server == NULL) {
		return 1;
	}

    if (orange_server_listen(server, &lws_config) != 0) {
    	orange_server_delete(server);
        return 1;
    }

	signal(SIGINT, handle_sigint); 
	signal(SIGUSR1, handle_sigint); 

	struct orange * ctx = orange_new(&rpc_config);
	if (ctx == NULL) {
		orange_server_delete(server);
		return 1;
	}

	struct orange_rpc * rpc = NULL;

	if (orange_rpc_new(&rpc, server, ctx) != 0) {
		orange_delete(&ctx);
		orange_server_delete(server);
		return 1;
	}

	if (orange_usock_server_start(ctx, socket_path) != 0) {
		orange_rpc_delete(&rpc);
		orange_delete(&ctx);
		orange_server_delete(server);
		return 1;
	}

	LOG("neo-orangerpcd JSON-RPC over websocket server started (%d)\n", getpid());

	pthread_mutex_lock(&runlock);
	pthread_cond_wait(&runcond, &runlock);
	pthread_mutex_unlock(&runlock);

	orange_usock_server_stop();
	orange_rpc_delete(&rpc);
	orange_delete(&ctx);
	orange_server_delete(server);

	LOG("neo-orangerpcd JSON-RPC over websocket server exiting (%d)\n", getpid());

	pthread_mutex_destroy(&runlock); 
	pthread_cond_destroy(&runcond); 

	closelog(); 
	return 0; 
}
