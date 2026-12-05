//
// Created by Riley J. Theriault (she/her) on 12/4/26.
// Email: rileyjtheriault@gmail.com
//

#include "exec.h"

#include <poll.h>
#include <errno.h>
#include <unistd.h>
#include <stdlib.h>
#include <sys/wait.h>

#include "utils/internal.h"

int orange_exec(const char * path, char * const argv[], char * const envp[],
                char * stdout_buf, const size_t stdout_buf_size, char * stderr_buf, const size_t stderr_buf_size) {

    int stdout_pipe[2];
    int stderr_pipe[2];

    if (pipe(stdout_pipe) != 0 || pipe(stderr_pipe) != 0) {
        ERROR("Pipe failed!\n");
        return -1;
    }

    const pid_t pid = fork();
    if (pid < 0) {
        ERROR("Fork failed!\n");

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
            ERROR("Duplicate fd failed!\n");
            _exit(127);
        }

        close(stdout_pipe[1]);
        close(stderr_pipe[1]);

        execve(path, argv, envp);

        ERROR("Failed to execute binary at path: %s!\n", path);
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
        const int ret = poll(fds, 2, ORANGE_EXEC_TIMEOUT);

        if (ret < 0) {
            if (errno == EINTR) {
                continue;
            }

            break;
        }

        if (ret == 0) {
            ERROR("Execution of binary %s failed!\n", path);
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
