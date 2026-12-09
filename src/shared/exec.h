//
// Created by Riley J. Theriault (she/her) on 12/4/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_SHARED_EXEC_H
#define ORANGERPCD_SHARED_EXEC_H

#define ORANGE_EXEC_TIMEOUT 30000
#include <stddef.h>

#define ORANGE_EXEC_STDOUT_MAX 8192
#define ORANGE_EXEC_STDERR_MAX 4096

int orange_exec(const char * path, char * const argv[], char * const envp[],
                char * stdout_buf, size_t stdout_buf_size, char * stderr_buf, size_t stderr_buf_size);

#endif //ORANGERPCD_SHARED_EXEC_H
