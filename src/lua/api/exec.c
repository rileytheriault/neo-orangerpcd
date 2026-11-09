//
// Created by Riley J. Theriault (she/her) on 11/8/26.
// Email: rileyjtheriault@gmail.com
//

#include "exec.h"

#include <stdbool.h>
#include <unistd.h>
#include <poll.h>
#include <sys/wait.h>
#include <errno.h>

#include "../orange_lua.h"
#include "../../utils/internal.h"
#include "../../blobpack/blob.h"

static int _spawn(const char * path, char * const argv[], char * const envp[],
                  char * stdout_buf, const size_t stdout_buf_size, char * stderr_buf, const size_t stderr_buf_size) {

    int stdout_pipe[2];
    int stderr_pipe[2];

    if (pipe(stdout_pipe) != 0 || pipe(stderr_pipe) != 0) {
        ERROR("_spawn: Pipe failed!\n");
        return -1;
    }

    const pid_t pid = fork();
    if (pid < 0) {
        ERROR("_spawn: Fork failed!\n");

        close(stdout_pipe[0]);
        close(stdout_pipe[1]);

        close(stderr_pipe[0]);
        close(stderr_pipe[1]);

        return -1;
    }

    if (pid == 0) {
        close(stdout_pipe[0]);
        close(stderr_pipe[0]);

        if (dup2(stdout_pipe[1], STDOUT_FILENO) < 0 || dup2(stderr_pipe[1], STDERR_FILENO) < 0) {
            ERROR("_spawn: Duplicate fd failed!\n");
            _exit(127);
        }

        close(stdout_pipe[1]);
        close(stderr_pipe[1]);

        execve(path, argv, envp);

        ERROR("_spawn: Failed to execute binary at path: %s!\n", path);
        _exit(127);
    }

    close(stdout_pipe[1]);
    close(stderr_pipe[1]);

    size_t stdout_length = 0;
    size_t stderr_length = 0;
    stdout_buf[0] = '\0';
    stderr_buf[0] = '\0';

    struct pollfd fds[2] = { 0 };
    fds[0].fd = stdout_pipe[0];
    fds[0].events = POLLIN | POLLHUP;
    fds[1].fd = stderr_pipe[0];
    fds[1].events = POLLIN | POLLHUP;

    int active_fds = 2;
    while (active_fds > 0) {
        const int ret = poll(fds, 2, ORANGE_LUA_EXEC_TIMEOUT);

        if (ret < 0) {
            if (errno == EINTR) {
                continue;
            }

            break;
        }

        if (ret == 0) {
            ERROR("_spawn: Execution of binary %s failed!\n", path);
            break;
        }

        if (fds[0].revents & POLLIN) {
            const ssize_t n = read(stdout_pipe[0], stdout_buf + stdout_length, stdout_buf_size - stdout_length - 1);

            if (n > 0) {
                stdout_length += n;
                stdout_buf[stdout_length] = '\0';
            } else {
                fds[0].events = 0;
                active_fds--;
            }
        } else if (fds[0].revents & (POLLHUP | POLLERR)) {
            fds[0].events = 0;
            active_fds--;
        }

        if (fds[1].revents & POLLIN) {
            const ssize_t n = read(stderr_pipe[0], stderr_buf + stderr_length, stderr_buf_size - stderr_length - 1);

            if (n > 0) {
                stderr_length += n;
                stderr_buf[stderr_length] = '\0';
            } else {
                fds[1].events = 0;
                active_fds--;
            }
        } else if (fds[1].revents & (POLLHUP | POLLERR)) {
            fds[1].events = 0;
            active_fds--;
        }
    }

    close(stdout_pipe[0]);
    close(stderr_pipe[0]);

    int status;
    pid_t waited_pid;
    do {
        waited_pid = waitpid(pid, &status, 0);
    } while (waited_pid < 0 && errno == EINTR);

    if (WIFEXITED(status)) {
        return WEXITSTATUS(status);
    }

    return -1;
}

static int l_exec(lua_State * L) {
    const char * path = lua_tostring(L, 1);
    if (path == NULL) {
        ERROR("l_exec: Path is null!\n");

        lua_pushnil(L);
        return 1;
    }

    struct orange_blob argv_blob = { 0 };
    if (orange_blob_init(&argv_blob, NULL, 0) != 0) {
        ERROR("l_exec: Failed to initialize blob buffer!\n");

        lua_pushnil(L);
        return 1;
    }

    if (orange_lua_table_to_blob_array(L, &argv_blob) != 0) {
        ERROR("l_exec: Failed to put args into blob array!\n");

        orange_blob_free(&argv_blob);

        lua_pushnil(L);
        return 1;
    }

    const struct orange_blob_field * argv_array = orange_blob_field_first_child(orange_blob_head(&argv_blob));

    int argc = 0;
    const struct orange_blob_field * arg = NULL;

    orange_blob_field_for_each_child(argv_array, arg) {
        if (orange_blob_field_get_type(arg) != BLOB_FIELD_STRING) {
            ERROR("l_exec: Arguments must be strings!\n");

            orange_blob_free(&argv_blob);

            lua_pushnil(L);
            return 1;
        }

        argc++;
    }

    char ** argv = calloc(argc + 2, sizeof(char *));
    if (argv == NULL) {
        ERROR("l_exec: Failed to allocate argument list!\n");

        orange_blob_free(&argv_blob);

        lua_pushnil(L);
        return 1;
    }

    argv[0] = (char *)(path);

    int i = 0;
    orange_blob_field_for_each_child(argv_array, arg) {
        argv[i] = (char *)(orange_blob_field_get_string(arg));
        i++;
    }
    argv[i] = NULL;

    char * const envp[] = {
        "PATH=/usr/bin:/bin:/usr/sbin:/sbin",
        NULL
    };

    char stdout_buf[ORANGE_LUA_EXEC_STDOUT_MAX];
    char stderr_buf[ORANGE_LUA_EXEC_STDERR_MAX];
    stdout_buf[0] = '\0';
    stderr_buf[0] = '\0';

    const int exit_code = _spawn(path, argv, (char * const *)(envp), stdout_buf, sizeof(stdout_buf), stderr_buf, sizeof(stderr_buf));

    free(argv);
    orange_blob_free(&argv_blob);

    if (exit_code < 0) {
        ERROR("l_exec: Failed to run executable: %s!\n", path);

        lua_pushnil(L);
        return 1;
    }

    DEBUG("l_exec: stdout: %s\n", stdout_buf);
    DEBUG("l_exec: stderr: %s\n", stderr_buf);

    lua_pushinteger(L, exit_code);
    lua_pushstring(L, stdout_buf);
    lua_pushstring(L, stderr_buf);

    return 3;
}

void orange_lua_publish_exec_api(lua_State * L) {
    lua_newtable(L);

    lua_pushstring(L, "run");
    lua_pushcfunction(L, l_exec);
    lua_settable(L, -3);

    lua_setglobal(L, "EXEC");
}