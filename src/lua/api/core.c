//
// Created by Riley J. Theriault (she/her) on 10/30/26.
// Email: rileyjtheriault@gmail.com
//

#include "core.h"

#ifdef ORANGE_WITH_DEPRECATED_LUA_API

#include <lauxlib.h>
#include <string.h>
#include <unistd.h>
#include <stdbool.h>
#include <stdlib.h>
#include <signal.h>
#include <bits/signum.h>

#include "lib/encoding/base64.h"
#include "internal.h"

static int l_core_fork_shell(lua_State *L){
	const char *cmd = luaL_checkstring(L, 1);
	if(!cmd) {
		lua_pushboolean(L, false);
		return 1;
	}

	if(fork() == 0){
		int r = system(cmd);
		exit(r);
	}

	lua_pushboolean(L, true);
	return 1;
}

// ++ DEFERRED SHELL IMPLEMENTATION
#include <pthread.h>
#include "utils/utype/avl.h"
#include "utils/utype/avl-cmp.h"
#include <sys/prctl.h>

#include "../../utils/util.h"
static struct avl_tree _deferred_commands;
static pthread_mutex_t _deferred_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t _deferred_cond = PTHREAD_COND_INITIALIZER;
static pthread_t _deferred_thread;
static bool _deferred_running = false;

struct deferred_command {
	struct avl_node avl;
	struct timespec ts_run;
	char *command;
};

static void *_deferred_worker(void *ptr){
	prctl(PR_SET_NAME, "deferred_shell");
	pthread_mutex_lock(&_deferred_lock);
	while(_deferred_running){
		struct deferred_command *cmd, *tmp;
		struct timespec ts_sleep_until;
		struct timespec ts_now;

		timespec_now(&ts_now);

		// set maximum timeout to 1 sec
		timespec_from_now_us(&ts_sleep_until, 1000000UL);

		// go through the list and either run commands that need to run
		// or update our timeout to the time we need to sleep until next command needs to run
		avl_for_each_element_safe(&_deferred_commands, cmd, avl, tmp){
			if(timespec_before(&cmd->ts_run, &ts_now)){
				int __attribute__((unused)) ret = system(cmd->command);

				// remove the command from the list
				avl_delete(&_deferred_commands, &cmd->avl);
				free(cmd->command);
				free(cmd);
			} else if(timespec_before(&cmd->ts_run, &ts_sleep_until)){
				memcpy(&ts_sleep_until, &cmd->ts_run, sizeof(struct timespec));
			}
		}

		// put us into interruptible sleep with mutex unlocked until timeout expires
		// sleep can be interrupted by a new command being added into the list
		// if sleep is interrupted for any other reason, then we check if timeout expired and go back to sleep if it has not.
		while(_deferred_running && avl_size(&_deferred_commands) == 0 && !timespec_expired(&ts_sleep_until)){
			// unlock mutex and wait for new messages until it's time to do some processing
			pthread_cond_timedwait(&_deferred_cond, &_deferred_lock, &ts_sleep_until);
		}
	}
	pthread_mutex_unlock(&_deferred_lock);
	return NULL;
}

static void _orange_lua_start_deferred_queue(void){
	avl_init(&_deferred_commands, avl_strcmp, false, NULL);
	_deferred_running = true;
	pthread_create(&_deferred_thread, NULL, _deferred_worker, NULL);
}

static void _orange_lua_stop_deferred_queue(void){
	pthread_mutex_lock(&_deferred_lock);
	_deferred_running = false;
	pthread_mutex_unlock(&_deferred_lock);

	pthread_join(_deferred_thread, NULL);

	// deferred queue is always empty when we get here
}

static int l_core_deferred_shell(lua_State *L){
	const char *cmd = luaL_checkstring(L, 1);
	const uint32_t timeout = luaL_checkinteger(L, 2) * 1000;  // argument is in ms

	if(!cmd) {
		lua_pushboolean(L, false);
		return 1;
	}

	pthread_mutex_lock(&_deferred_lock);

	// if the deferred queue is not running then we start it here
	if(!_deferred_running){
		_orange_lua_start_deferred_queue();
		atexit(&_orange_lua_stop_deferred_queue);
	}

	struct deferred_command *cm = NULL;
	if((cm = avl_find_element(&_deferred_commands, cmd, cm, avl))){
		// update timeout and exit
		TRACE("Found existing entry for deferred command [%s].. updating timeout to %d.\n", cmd, timeout);
		timespec_from_now_us(&cm->ts_run, timeout);
		pthread_cond_signal(&_deferred_cond);
		pthread_mutex_unlock(&_deferred_lock);
		lua_pushboolean(L, true);
		return 1;
	}

	TRACE("Inserting new deferred command [%s] with timeout %d\n", cmd, timeout);
	cm = calloc(1, sizeof(struct deferred_command));
	cm->command = calloc(1, strlen(cmd) + 1);
	timespec_from_now_us(&cm->ts_run, timeout);
	strcpy(cm->command, cmd);
	cm->avl.key = cm->command;

	avl_insert(&_deferred_commands, &cm->avl);
	pthread_cond_signal(&_deferred_cond);
	pthread_mutex_unlock(&_deferred_lock);

	lua_pushboolean(L, true);
	return 1;
}

// -- DEFERRED SHELL
// ++ NAMED LOCKS IMPLEMENTATION
static struct avl_tree _locks;
static pthread_mutex_t _locks_lock = PTHREAD_MUTEX_INITIALIZER;

struct lock_node {
	struct avl_node avl;
	char *name;
	pthread_mutex_t lock;
};

static void __attribute__((constructor)) _locks_init(void){
	avl_init(&_locks, avl_strcmp, false, NULL);
}

static int l_core_lock(lua_State *L){
	const char *name = luaL_checkstring(L, 1);
	if(!name){
		lua_pushboolean(L, false);
		return 1;
	}
	pthread_mutex_lock(&_locks_lock);
	struct lock_node *node = avl_find_element(&_locks, name, node, avl);
	if(!node){
		node = calloc(1, sizeof(struct lock_node));
		node->name = calloc(1, strlen(name) + 1);
		strcpy(node->name, name);
		node->avl.key = node->name;
		pthread_mutex_init(&node->lock, NULL);
		avl_insert(&_locks, &node->avl);
	}

	TRACE("lock: locking named lock (%s)\n", node->name);
	pthread_mutex_lock(&node->lock);

	pthread_mutex_unlock(&_locks_lock);

	lua_pushboolean(L, true);
	return 1;
}

static int l_core_unlock(lua_State *L){
	const char *name = luaL_checkstring(L, 1);
	if(!name){
		lua_pushboolean(L, false);
		return 1;
	}
	pthread_mutex_lock(&_locks_lock);
	struct lock_node *node = avl_find_element(&_locks, name, node, avl);
	if(!node){
		pthread_mutex_unlock(&_locks_lock);
		lua_pushboolean(L, false);
		return 1;
	}

	TRACE("lock: unlocking named lock (%s)\n", node->name);
	pthread_mutex_unlock(&node->lock);

	// free the node
	avl_delete(&_locks, &node->avl);
	pthread_mutex_destroy(&node->lock);
	free(node->name);
	free(node);

	pthread_mutex_unlock(&_locks_lock);

	lua_pushboolean(L, true);
	return 1;
}

// -- NAMED LOCKS
static int l_core_b64e(lua_State *L){
	const char *cmd = luaL_checkstring(L, 1);
	if(!cmd) {
		lua_pushboolean(L, false);
		return 1;
	}
	int size = strlen(cmd) * 2 + 1;
	char *b64string = malloc(size);
	memset(b64string, 0, size);
	int n = base64_encode(cmd, b64string, size);
	b64string[n] = 0;
	TRACE("b64: %s %s %d\n", cmd, b64string, n);
	lua_pushstring(L, b64string);
	free(b64string);
	return 1;
}

//! used by lua scripts to send user signal to current process
static int l_core_interrupt(lua_State *L){
	int ret = luaL_checkint(L, 1);
	raise(SIGUSR1);
	return 0;
}

void orange_lua_publish_core_api(lua_State *L){
	lua_newtable(L);
	lua_pushstring(L, "forkshell"); lua_pushcfunction(L, l_core_fork_shell); lua_settable(L, -3);
	lua_pushstring(L, "deferredshell"); lua_pushcfunction(L, l_core_deferred_shell); lua_settable(L, -3);
	lua_pushstring(L, "lock"); lua_pushcfunction(L, l_core_lock); lua_settable(L, -3);
	lua_pushstring(L, "unlock"); lua_pushcfunction(L, l_core_unlock); lua_settable(L, -3);
	lua_pushstring(L, "b64_encode"); lua_pushcfunction(L, l_core_b64e); lua_settable(L, -3);
	lua_pushstring(L, "__interrupt"); lua_pushcfunction(L, l_core_interrupt); lua_settable(L, -3);
	lua_setglobal(L, "CORE");
}

#endif //ORANGE_WITH_DEPRECATED_LUA_API