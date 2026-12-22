//
// Created by Riley J. Theriault (she/her) on 12/20/26.
// Email: rileyjtheriault@gmail.com
//

#include "orange_usock_client.h"

#include <errno.h>
#include <string.h>
#include <unistd.h>
#include <sys/un.h>
#include <sys/socket.h>
#include <netinet/in.h>

#include "orange_usock_client_logging.h"

int orange_usock_client_connect(struct orange_usock_client * self, const char * socket_path) {
    char errbuf[256];

    self->fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (self->fd < 0) {
        ERROR("socket() failed! Error: %s\n", strerror_r(errno, errbuf, sizeof(errbuf)));
        return -1;
    }

    struct sockaddr_un addr = { 0 };
    addr.sun_family = AF_UNIX;
    const size_t socket_path_len = strlen(socket_path);
    if (socket_path_len >= sizeof(addr.sun_path)) {
        close(self->fd);
        ERROR("Socket path too long! Maximum is %zu characters, got %zu.\n", sizeof(addr.sun_path) - 1, socket_path_len);
        return -1;
    }
    memcpy(addr.sun_path, socket_path, socket_path_len);
    addr.sun_path[socket_path_len] = '\0';

    if (connect(self->fd, (struct sockaddr *)(&addr), sizeof(addr)) < 0) {
        close(self->fd);
        ERROR("connect() failed! Error: %s\n", strerror_r(errno, errbuf, sizeof(errbuf)));
        return -1;
    }

    INIT_LIST_HEAD(&self->responses);

    return 0;
}

void orange_usock_client_disconnect(struct orange_usock_client * self) {
    close(self->fd);
    self->fd = -1;
    struct orange_usock_response * response = NULL;
    struct orange_usock_response * temp_response = NULL;
    list_for_each_entry_safe(response, temp_response, &self->responses, _list) {
        free(response);
    }
    list_del_init(&self->responses);
}

void orange_usock_response_free(struct orange_usock_response ** response) {
    if (response == NULL || *response == NULL) {
        return;
    }
    list_del(&(*response)->_list);
    free(*response);
    *response = NULL;
}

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

static struct orange_usock_response * _socket_send_request(struct orange_usock_client * self, struct orange_blob * req_blob) {
    const uint32_t req_len = orange_blob_field_padded_length(orange_blob_head(req_blob));
    const uint32_t req_net_len = htonl(req_len);
    if (_socket_write(self->fd, &req_net_len, sizeof(req_net_len)) < 0 ||
        _socket_write(self->fd, req_blob->buffer, req_len) < 0) {
        orange_blob_free(req_blob);
        ERROR("Socket write error!\n");
        return NULL;
        }
    orange_blob_free(req_blob);

    uint32_t res_net_len = 0;
    if (_socket_read(self->fd, &res_net_len, sizeof(res_net_len)) != sizeof(res_net_len)) {
        ERROR("Socket read error!\n");
        return NULL;
    }
    const uint32_t res_len = ntohl(res_net_len);
    if (res_len == 0 || res_len > ORANGE_BLOB_MAX_SIZE) {
        ERROR("Invalid response blob size: %zu!\n", res_len);
        return NULL;
    }

    uint8_t * res_buf = malloc(sizeof(struct orange_usock_response) + res_len);

    struct orange_usock_response * response = (struct orange_usock_response *)(res_buf);
    if (response == NULL) {
        ERROR("Failed to allocate memory for socket response!\n");
        return NULL;
    }
    response->_blob.buffer = res_buf + sizeof(struct orange_usock_response);
    response->_blob.buf_size = res_len;
    orange_blob_reset(&response->_blob);
    if (orange_blob_init(&response->_blob, res_len) != 0) {
        free(response);
        ERROR("Failed to allocate memory for socket response blob!\n");
        return NULL;
    }
    if (_socket_read(self->fd, response->_blob.buffer, res_len) != res_len) {
        free(response);
        ERROR("Socket read error!\n");
        return NULL;
    }
    response->message = orange_blob_field_first_child(orange_blob_head(&response->_blob));
    list_add_tail(&response->_list, &self->responses);

    return response;
}

struct orange_usock_response * orange_usock_client_call(struct orange_usock_client * self, const char * object,
                                                        const char * method, const struct orange_blob_field /* nullable */ * args) {
    const uint32_t args_len = args != NULL ? orange_blob_field_padded_length(args) : 0;

    struct orange_blob req_blob = { 0 };
    if (orange_blob_init(&req_blob, args_len + 0x80) != 0) {
        ERROR("Failed to initialize request buffer!\n");
        return NULL;
    }
    const orange_blob_offset_t req_array = orange_blob_open_array(&req_blob);
    orange_blob_put_string(&req_blob, "call");
    const orange_blob_offset_t params_array = orange_blob_open_array(&req_blob);
    orange_blob_put_string(&req_blob, object);
    orange_blob_put_string(&req_blob, method);
    if (args != NULL) {
        orange_blob_put_field(&req_blob, args);
    } else {
        const orange_blob_offset_t t = orange_blob_open_table(&req_blob);
        orange_blob_close_table(&req_blob, t);
    }
    orange_blob_close_array(&req_blob, params_array);
    orange_blob_close_array(&req_blob, req_array);

    return _socket_send_request(self, &req_blob);
}

struct orange_usock_response * orange_usock_client_list(struct orange_usock_client * self, const char /* nullable */ * filter) {
    struct orange_blob req_blob = { 0 };
    if (orange_blob_init(&req_blob, 0x40) != 0) {
        ERROR("Failed to initialize request buffer!\n");
        return NULL;
    }
    const orange_blob_offset_t req_array = orange_blob_open_array(&req_blob);
    orange_blob_put_string(&req_blob, "list");
    const orange_blob_offset_t params_array = orange_blob_open_array(&req_blob);
    if (filter != NULL) {
        orange_blob_put_string(&req_blob, filter);
    }
    orange_blob_close_array(&req_blob, params_array);
    orange_blob_close_array(&req_blob, req_array);

    return _socket_send_request(self, &req_blob);
}
