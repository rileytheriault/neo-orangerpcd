//
// Created by Riley J. Theriault (she/her) on 12/16/26.
// Email: rileyjtheriault@gmail.com
//

#define _GNU_SOURCE
#include "orange_usock_server.h"

#include <pwd.h>
#include <errno.h>
#include <signal.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/un.h>
#include <sys/stat.h>
#include <fcntl.h>
// ReSharper disable once CppUnusedIncludeDirective
#include <arpa/inet.h>
#include <sys/socket.h>
#include <netinet/in.h>

#include "internal.h"
#include "rpc/orange.h"
#include "rpc/json_rpc.h"
#include "blobpack/orange_blob.h"
#include "blobpack/orange_blob_policy.h"

static struct orange * g_ctx = NULL;
static pthread_mutex_t g_ctx_lock = PTHREAD_MUTEX_INITIALIZER;

static ssize_t _socket_read(const int fd, void * dst, const size_t n) {
    uint8_t * pos = (uint8_t *)(dst);
    size_t left = n;
    while (left > 0) {
        const ssize_t r = read(fd, pos, left);
        if (r == 0) {
            return left == n ? 0 : -1;
        }
        if (r <= 0) {
            if (r < 0 && errno == EINTR) {
                continue;
            }
            return -1;
        }
        pos += (size_t)(r);
        left -= (size_t)(r);
    }
    return (ssize_t)(n);
}

static int _socket_write(const int fd, const void * src, const size_t n) {
    const uint8_t * pos = (const uint8_t *)(src);
    size_t left = n;
    while (left > 0) {
        const ssize_t w = write(fd, pos, left);
        if (w < 0) {
            if (errno == EINTR) {
                continue;
            }
            return -1;
        }
        pos += (size_t)(w);
        left -= (size_t)(w);
    }
    return 0;
}

static int _get_username(const uid_t uid, char ** out) {
    const long sysconf_size = sysconf(_SC_GETPW_R_SIZE_MAX);
    size_t bufsize = sysconf_size > 0 ? sysconf_size : 4096;
    char * buf = malloc(bufsize);
    if (buf == NULL) {
        ERROR("Failed to allocate a %zu byte buffer for getpwuid_r()!\n", bufsize);
        return -1;
    }

    struct passwd pwd = { 0 };
    struct passwd * result = NULL;
    int ret;
    while ((ret = getpwuid_r(uid, &pwd, buf, bufsize, &result)) == ERANGE) {
        bufsize *= 2;
        char * resized = realloc(buf, bufsize);
        if (resized == NULL) {
            ERROR("Failed to resize buffer to %zu bytes for getpwuid_r()!\n", bufsize);
            goto error;
        }
        buf = resized;
    }

    if (ret != 0) {
        char errbuf[256];
        ERROR("getpwuid_r() failed! Error: %s\n", strerror_r(ret, errbuf, sizeof(errbuf)));
        goto error;
    }
    if (result == NULL) {
        ERROR("User with ID %i not found!\n", uid);
        goto error;
    }

    *out = strdup(pwd.pw_name);
    if (*out == NULL) {
        ERROR("Failed to strdup username!\n");
        goto error;
    }

    free(buf);
    return 0;

error:
    free(buf);
    return -1;
}

static int _validate_blob_field(const struct orange_blob_field * field, const uint8_t * blob_end, const int depth) {
    if (depth >= ORANGE_USOCK_MAX_BLOB_DEPTH) {
        DEBUG("Depth limit exceeded!\n");
        return -1;
    }
    if ((const uint8_t *)(field) + sizeof(struct orange_blob_field) > blob_end) {
        DEBUG("Header is out of bounds!\n");
        return -1;
    }
    const size_t data_len = orange_blob_field_data_length(field);
    if ((const uint8_t *)(field) + sizeof(struct orange_blob_field) + data_len > blob_end) {
        DEBUG("Field data is out of bounds!\n");
        return -1;
    }
    switch (orange_blob_field_type(field)) {
        case ORANGE_BLOB_FIELD_STRING: {
            if (*(orange_blob_field_get_string(field) + data_len - 1) != '\0') {
                DEBUG("String isn't properly null terminated!\n");
                return -1;
            }
            break;
        }
        case ORANGE_BLOB_FIELD_BOOL: {
            if (data_len != 0) {
                DEBUG("Invalid bool length!\n");
                return -1;
            }
            break;
        }
        case ORANGE_BLOB_FIELD_NULL: {
            if (data_len != 0) {
                DEBUG("Invalid null length!\n");
                return -1;
            }
            break;
        }
        case ORANGE_BLOB_FIELD_HEAD: {
            if (depth != 0) {
                DEBUG("Unexpected head element!\n");
                return -1;
            }
            // fallthrough
        }
        case ORANGE_BLOB_FIELD_ARRAY: {
            if (!orange_blob_field_flag(field)) {
                DEBUG("Array is not closed!\n");
                return -1;
            }
            const struct orange_blob_field * item;
            orange_blob_field_for_each_child(field, item) {
                if (_validate_blob_field(item, blob_end, depth + 1) != 0) {
                    return -1;
                }
            }
            break;
        }
        case ORANGE_BLOB_FIELD_TABLE: {
            if (!orange_blob_field_flag(field)) {
                DEBUG("Table is not closed!\n");
                return -1;
            }
            const struct orange_blob_field * key;
            const struct orange_blob_field * value;
            orange_blob_field_for_each_kv(field, key, value) {
                if (orange_blob_field_type(key) != ORANGE_BLOB_FIELD_STRING) {
                    DEBUG("Table keys must be strings!\n");
                    return -1;
                }
                if (_validate_blob_field(key, blob_end, depth + 1) != 0) {
                    return -1;
                }
                if (_validate_blob_field(value, blob_end, depth + 1) != 0) {
                    return -1;
                }
            }
            break;
        }
        case ORANGE_BLOB_FIELD_INT8: {
            if (data_len != sizeof(int8_t)) {
                DEBUG("Invalid int8 length");
                return -1;
            }
            break;
        }
        case ORANGE_BLOB_FIELD_INT16: {
            if (data_len != sizeof(int16_t)) {
                DEBUG("Invalid int16 length");
                return -1;
            }
            break;
        }
        case ORANGE_BLOB_FIELD_INT32: {
            if (data_len != sizeof(int32_t)) {
                DEBUG("Invalid int32 length");
                return -1;
            }
            break;
        }
        case ORANGE_BLOB_FIELD_INT64: {
            if (data_len != sizeof(int64_t)) {
                DEBUG("Invalid int64 length");
                return -1;
            }
            break;
        }
        case ORANGE_BLOB_FIELD_FLOAT32: {
            if (data_len != sizeof(float)) {
                DEBUG("Invalid float length");
                return -1;
            }
            break;
        }
        case ORANGE_BLOB_FIELD_FLOAT64: {
            if (data_len != sizeof(double)) {
                DEBUG("Invalid double length");
                return -1;
            }
            break;
        }
        default: {
            return -1;
        }
    }
    return 0;
}

static int _validate_blob(const struct orange_blob * blob, const size_t len) {
    if (orange_blob_raw_size(blob) != len) {
        return -1;
    }
    const struct orange_blob_field * head = orange_blob_head(blob);
    if (orange_blob_field_type(head) != ORANGE_BLOB_FIELD_HEAD) {
        return -1;
    }
    if (_validate_blob_field(head, (const uint8_t *)(blob->buffer) + len, 0) != 0) {
        return -1;
    }
    return 0;
}

static int _parse_request(const struct orange_blob * req_blob, const char ** rpc_method,
                          const struct orange_blob_field ** params, struct orange_blob * res_blob) {
    struct orange_blob_policy policy[] = {
        { .name = "method", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .flags = ORANGE_BLOB_POLICY_REQUIRED },
        { .name = "params", .type = ORANGE_BLOB_FIELD_ARRAY, .value = NULL, .flags = ORANGE_BLOB_POLICY_REQUIRED }
    };

    const struct orange_blob_field * field = orange_blob_field_first_child(orange_blob_head(req_blob));

    if (orange_blob_field_parse_array_values(field, policy, 2, res_blob) != 0) {
        return -1;
    }

    *rpc_method = orange_blob_field_get_string(policy[0].value);
    *params = policy[1].value;

    return 0;
}

static int _parse_list(const struct orange_blob_field * params, const char ** filter,
                       struct orange_blob * res_blob) {
    struct orange_blob_policy policy[] = {
        { .name = "filter", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .flags = ORANGE_BLOB_POLICY_OPTIONAL },
    };

    if (orange_blob_field_parse_array_values(params, policy, 1, res_blob) != 0) {
        orange_blob_add_jsonrpc_error(res_blob, JSONRPC_ERROR_INVALID_REQUEST);
        return -1;
    }

    *filter = policy[0].value != NULL ? orange_blob_field_get_string(policy[0].value) : NULL;

    return 0;
}

static int _orange_usock_server_process_request(struct orange_blob * req_blob, struct orange_session * session,
                                                struct orange_blob ** out_res) {
    struct orange_jsonrpc_response response = { 0 };
    struct orange_blob * res_blob = &response.message.buf;
    if (orange_blob_init(res_blob, 0) != 0) {
        ERROR("Failed to initialize blob for response!\n");
        goto error;
    }
    const orange_blob_offset_t res_table = orange_blob_open_table(res_blob);
    response.response_table = res_table;

    const char * rpc_method = NULL;
    const struct orange_blob_field * rpc_params = NULL;
    if (_parse_request(req_blob, &rpc_method, &rpc_params, res_blob) != 0) {
        goto finish;
    }

    if (strcmp(rpc_method, "call") == 0) {
        struct orange_blob_policy policy[] = {
            { .name = "object", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .flags = ORANGE_BLOB_POLICY_REQUIRED },
            { .name = "method", .type = ORANGE_BLOB_FIELD_STRING, .value = NULL, .flags = ORANGE_BLOB_POLICY_REQUIRED },
            { .name = "args", .type = ORANGE_BLOB_FIELD_TABLE, .value = NULL, .flags = ORANGE_BLOB_POLICY_REQUIRED }
        };
        if (orange_blob_field_parse_array_values(rpc_params, policy, 3, res_blob) != 0) {
            orange_blob_add_jsonrpc_error(res_blob, JSONRPC_ERROR_INVALID_REQUEST);
            goto finish;
        }
        bool access = false;
        if (orange_session_access(session, "rpc", orange_blob_field_get_string(policy[0].value),
            orange_blob_field_get_string(policy[1].value), "x", &access) != 0 || !access) {
            orange_blob_add_jsonrpc_error(res_blob, JSONRPC_ERROR_ACCESS_DENIED);
            goto finish;
        }
        struct orange_rpc_task task = {
            .response = &response,
            .session = session,
            .args_blob = req_blob,
            .object = policy[0].value,
            .method = policy[1].value,
            .args = policy[2].value,
            .internal = true
        };
        if (orange_rpc_worker_process_task(g_ctx->rpc_worker, &task) == NULL) {
            return -1;
        }
    } else if (strcmp(rpc_method, "list") == 0) {
        const char * filter = NULL;
        if (_parse_list(rpc_params, &filter, res_blob) != 0) {
            goto finish;
        }
        orange_blob_put_string(res_blob, "result");
        const orange_blob_offset_t obj_table = orange_blob_open_table(res_blob);
        orange_rpc_methods_to_blob(g_ctx->rpc_worker, session, filter, res_blob);
        orange_blob_close_table(res_blob, obj_table);
    } else {
        orange_blob_add_jsonrpc_error(res_blob, JSONRPC_ERROR_METHOD_NOT_FOUND);
    }

finish:
    orange_blob_free(req_blob);
    orange_blob_close_table(res_blob, response.response_table);
    *out_res = res_blob;
    return 0;
error:
    orange_blob_free(req_blob);
    return -1;
}

// ReSharper disable once CppParameterMayBeConstPtrOrRef
static void * _orange_usock_client_worker_thread(void * _fd) {
    const int fd = *(const int *)(_fd);
    free(_fd);

    struct ucred cred = { 0 };
    socklen_t cred_len = sizeof(cred);
    if (getsockopt(fd, SOL_SOCKET, SO_PEERCRED, &cred, &cred_len) < 0 || cred_len != sizeof(cred)) {
        ERROR("getsockopt() failed!\n");
        goto close_sock;
    }

    char * username = NULL;
    if (_get_username(cred.uid, &username) != 0) {
        goto close_sock;
    }

    pthread_mutex_lock(&g_ctx_lock);
    if (g_ctx == NULL) {
        pthread_mutex_unlock(&g_ctx_lock);
        goto free_username;
    }
    struct orange_user * user = orange_get_user(g_ctx, username);
    struct orange_group * group = orange_get_group(g_ctx, cred.gid);
    if (user == NULL && group == NULL) {
        pthread_mutex_unlock(&g_ctx_lock);
        goto free_username;
    }
    struct orange_session session = { 0 };
    if (orange_session_init(&session, user, group, g_ctx, 300, NULL) != 0) {
        pthread_mutex_unlock(&g_ctx_lock);
        goto free_username;
    }

    DEBUG("Socket client connected: (username: %s) (uid: %i) (gid: %i) (pid: %i)\n",
        username, cred.uid, cred.gid, cred.pid);

    while (g_ctx != NULL) {
        pthread_mutex_unlock(&g_ctx_lock);
        uint32_t net_len = 0;
        const ssize_t hdr = _socket_read(fd, &net_len, sizeof(net_len));
        if (hdr == 0) {
            goto exit;
        }
        if (hdr != sizeof(net_len)) {
            ERROR("Failed to read message header!\n");
            goto exit;
        }

        const uint32_t req_len = ntohl(net_len);
        if (req_len < sizeof(struct orange_blob_field) || req_len > ORANGE_BLOB_MAX_SIZE) {
            ERROR("Received invalid socket request from internal client! (username: %s) (uid: %i) (gid: %i) (pid: %i)\n",
                username, cred.uid, cred.gid, cred.pid);
            pthread_mutex_unlock(&g_ctx_lock);
            goto exit;
        }

        TRACE("Processing %zu byte socket request\n", req_len);

        struct orange_blob req_blob = { 0 };
        if (orange_blob_init(&req_blob, req_len) != 0) {
            ERROR("Failed to initialize blob for request!\n");
            goto exit;
        }

        if (_socket_read(fd, req_blob.buffer, req_len) != req_len) {
            orange_blob_free(&req_blob);
            ERROR("Socket read error\n");
            goto exit;
        }

        if (_validate_blob(&req_blob, req_len) != 0) {
            orange_blob_free(&req_blob);
            ERROR("Received invalid socket request from internal client! (username: %s) (uid: %i) (gid: %i) (pid: %i)\n",
                username, cred.uid, cred.gid, cred.pid);
            goto exit;
        }

        pthread_mutex_lock(&g_ctx_lock);
        if (g_ctx == NULL) {
            pthread_mutex_unlock(&g_ctx_lock);
            orange_blob_free(&req_blob);
            goto exit;
        }

        struct orange_blob * res_blob = NULL;
        if (_orange_usock_server_process_request(&req_blob, &session, &res_blob) != 0) {
            pthread_mutex_unlock(&g_ctx_lock);
            goto exit;
        }
        pthread_mutex_unlock(&g_ctx_lock);

        const uint32_t res_len = orange_blob_raw_size(res_blob);
        const uint32_t res_net_len = htonl(res_len);
        if (_socket_write(fd, &res_net_len, sizeof(res_net_len)) < 0 ||
            _socket_write(fd, res_blob->buffer, res_len) < 0) {
            orange_blob_free(res_blob);
            ERROR("Socket write error!\n");
            goto exit;
        }
        orange_blob_free(res_blob);

        TRACE("Sent back %zu byte response\n", res_len);

        pthread_mutex_lock(&g_ctx_lock);
    }
    pthread_mutex_unlock(&g_ctx_lock);

exit:
    orange_session_free(&session);
free_username:
    free(username);
close_sock:
    close(fd);
    return NULL;
}

// ReSharper disable once CppParameterMayBeConstPtrOrRef
static void * _orange_usock_server_thread(void * _addr) {
    struct sockaddr_un addr;
    memcpy(&addr, _addr, sizeof(struct sockaddr_un));
    free(_addr);

    const int server_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (server_fd < 0) {
        ERROR("Failed to create new socket!\n");
        return NULL;
    }

    unlink(addr.sun_path);

    char errbuf[256];
    if (bind(server_fd, (struct sockaddr *)(&addr), sizeof(addr)) < 0) {
        close(server_fd);
        ERROR("bind() failed! Error: %s\n", strerror_r(errno, errbuf, sizeof(errbuf)));
        return NULL;
    }

    if (listen(server_fd, 32) < 0) {
        ERROR("listen() failed! Error: %s\n", strerror_r(errno, errbuf, sizeof(errbuf)));
        goto exit;
    }

    pthread_mutex_lock(&g_ctx_lock);
    while (g_ctx != NULL) {
        pthread_mutex_unlock(&g_ctx_lock);

        const int client_fd = accept(server_fd, NULL, NULL);
        if (client_fd < 0) {
            if (errno == EINTR) continue;
            ERROR("accept() failed! Error: %s\n", strerror_r(errno, errbuf, sizeof(errbuf)));
            goto exit;
        }

        int * fd_ptr = malloc(sizeof(client_fd));
        if (fd_ptr == NULL) {
            close(client_fd);
            ERROR("Failed to allocate memory for client fd!\n");
            goto exit;
        }
        *fd_ptr = client_fd;

        pthread_t thread;
        pthread_attr_t attr;
        pthread_attr_init(&attr);
        pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
        if (pthread_create(&thread, &attr, _orange_usock_client_worker_thread, fd_ptr) != 0) {
            free(fd_ptr);
            close(client_fd);
            ERROR("Failed to create new thread for socket client!\n");
        }
        pthread_mutex_lock(&g_ctx_lock);
    }
    pthread_mutex_lock(&g_ctx_lock);

exit:
    close(server_fd);
    unlink(addr.sun_path);
    return NULL;
}

static int _check_socket_dir(const char * socket_path) {
    char * socket_path_copy = strdup(socket_path);
    if (socket_path_copy == NULL) {
        ERROR("Failed to strdup socket path!\n");
        return -1;
    }
    char * socket_dir_end = strrchr(socket_path_copy, '/');
    if (socket_dir_end == NULL) {
        ERROR("Invalid socket path: %s!\n", socket_path_copy);
        goto error;
    }
    *socket_dir_end = '\0';

    if (mkdir(socket_path_copy, 0755) != 0) {
        char errbuf[256];
        if (errno != EEXIST) {
            ERROR("Failed to create socket directory: %s. Error: %s\n", socket_path_copy, strerror_r(errno, errbuf, sizeof(errbuf)));
            goto error;
        }

        struct stat s = { 0 };
        if (stat(socket_path_copy, &s) != 0) {
            ERROR("Failed to call stat() on socket directory: %s! Error: %s\n", socket_path_copy, strerror_r(errno, errbuf, sizeof(errbuf)));
            goto error;
        }
        if (!S_ISDIR(s.st_mode)) {
            ERROR("Parent directory of socket path is not a directory: %s!\n", socket_path_copy);
            goto error;
        }
    }
    free(socket_path_copy);
    return 0;
error:
    free(socket_path_copy);
    return -1;
}

int orange_usock_server_start(struct orange * ctx, const char * socket_path) {
    if (_check_socket_dir(socket_path) != 0) {
        return -1;
    }

    struct sockaddr_un * addr = calloc(1, sizeof(struct sockaddr_un));
    if (addr == NULL) {
        ERROR("Failed to allocate memory for socket address!\n");
        return -1;
    }

    addr->sun_family = AF_UNIX;
    const size_t socket_path_len = strlen(socket_path);
    if (socket_path_len >= sizeof(addr->sun_path)) {
        free(addr);
        ERROR("Socket path too long! Maximum is %zu characters, got %zu.\n", sizeof(addr->sun_path) - 1, socket_path_len);
        return -1;
    }
    memcpy(addr->sun_path, socket_path, socket_path_len);
    addr->sun_path[socket_path_len] = '\0';

    g_ctx = ctx;

    pthread_t thread;
    pthread_attr_t attr;
    pthread_attr_init(&attr);
    pthread_attr_setdetachstate(&attr, PTHREAD_CREATE_DETACHED);
    if (pthread_create(&thread, &attr, _orange_usock_server_thread, addr) != 0) {
        free(addr);
        ERROR("Failed to create new thread for socket server!\n");
        return -1;
    }

    return 0;
}

void orange_usock_server_stop() {
    pthread_mutex_lock(&g_ctx_lock);
    g_ctx = NULL;
    pthread_mutex_unlock(&g_ctx_lock);
}
