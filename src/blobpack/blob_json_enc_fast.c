//
// Created by Riley J. Theriault (she/her) on 11/18/26.
// Email: rileyjtheriault@gmail.com
//

#include "blob_json_enc_fast.h"

struct json_buffer {
    char * buffer;
    char * offset;
    size_t size;
};

static const char hex_characters[] = "0123456789abcdef";

static int _buffer_check_resize(struct json_buffer * buffer, const size_t attr_len) {
    if (buffer->buffer + buffer->size <= buffer->offset + attr_len) {
        const size_t offset = (size_t)(buffer->offset - buffer->buffer);
        buffer->size <<= 1;
        buffer->buffer = realloc(buffer->buffer, buffer->size);
        if (buffer->buffer == NULL) {
            return -1;
        }
        buffer->offset = buffer->buffer + offset;
    }
    return 0;
}

static void _buffer_escape_string(struct json_buffer * buffer, const char * str) {
    while (true) {
        const uint8_t c = (uint8_t)(*str);

        switch (c) {
            case 0x00: {
                return;
            }
            case 0x08: {
                *(buffer->offset++) = '\\';
                *(buffer->offset++) = 'b';
                break;
            }
            case 0x09: {
                *(buffer->offset++) = '\\';
                *(buffer->offset++) = 't';
                break;
            }
            case 0x0a: {
                *(buffer->offset++) = '\\';
                *(buffer->offset++) = 'n';
                break;
            }
            case 0x0c: {
                *(buffer->offset++) = '\\';
                *(buffer->offset++) = 'f';
                break;
            }
            case 0x0d: {
                *(buffer->offset++) = '\\';
                *(buffer->offset++) = 'r';
                break;
            }
            case 0x22: {
                *(buffer->offset++) = '\\';
                *(buffer->offset++) = '"';
                break;
            }
            case 0x2f: {
                *(buffer->offset++) = '\\';
                *(buffer->offset++) = '\\';
                break;
            }
            case 0x01:
            case 0x02:
            case 0x03:
            case 0x04:
            case 0x05:
            case 0x06:
            case 0x07:
            case 0x0b:
            case 0x0e:
            case 0x0f:
            case 0x10:
            case 0x11:
            case 0x12:
            case 0x13:
            case 0x14:
            case 0x15:
            case 0x16:
            case 0x17:
            case 0x18:
            case 0x19:
            case 0x1a:
            case 0x1b:
            case 0x1c:
            case 0x1d:
            case 0x1e:
            case 0x1f: {
                *(buffer->offset++) = '\\';
                *(buffer->offset++) = 'u';
                *(buffer->offset++) = '0';
                *(buffer->offset++) = '0';
                *(buffer->offset++) = hex_characters[(c & 0xf0) >> 4];
                *(buffer->offset++) = hex_characters[c & 0x0f];
                break;
            }
            default: {
                *(buffer->offset++) = (char)(c);
                break;
            }
        }

        str++;
    }
}

static void _buffer_append_int(struct json_buffer * buffer, const int64_t n) {
    uint64_t abs = (n < 0) ? -n : n;
    char * start = buffer->offset;

    do {
        *(buffer->offset++) = (char)(48 + (abs % 10));
    } while (abs /= 10);

    if (n < 0) {
        *(buffer->offset++) = '-';
    }

    char * end = buffer->offset - 1;
    while (end > start) {
        const char tmp = *end;
        *(end--) = *start;
        *(start++) = tmp;
    }
}

static int _buffer_add_element(struct json_buffer * buffer, const struct orange_blob_field * element) {
    switch (orange_blob_field_get_type(element)) {
        case BLOB_FIELD_STRING: {
            if (_buffer_check_resize(buffer, orange_blob_field_data_len(element) + 2) != 0) {
                return -1;
            }

            *(buffer->offset++) = '"';
            _buffer_escape_string(buffer, orange_blob_field_get_string(element));
            *(buffer->offset++) = '"';

            break;
        }
        case BLOB_FIELD_INT8: {
            if (_buffer_check_resize(buffer, 4) != 0) {
                return -1;
            }

            _buffer_append_int(buffer, orange_blob_field_get_i8(element));

            break;
        }
        case BLOB_FIELD_INT16: {
            if (_buffer_check_resize(buffer, 6) != 0) {
                return -1;
            }

            _buffer_append_int(buffer, orange_blob_field_get_i16(element));

            break;
        }
        case BLOB_FIELD_INT32: {
            if (_buffer_check_resize(buffer, 11) != 0) {
                return -1;
            }

            _buffer_append_int(buffer, orange_blob_field_get_i32(element));

            break;
        }
        case BLOB_FIELD_INT64: {
            if (_buffer_check_resize(buffer, 20) != 0) {
                return -1;
            }

            _buffer_append_int(buffer, orange_blob_field_get_i64(element));

            break;
        }
        case BLOB_FIELD_FLOAT32: {
            char buf[64];
            const int snprintf_ret = snprintf(buf, sizeof(buf), "%f", (double)(unpack754_32(orange_blob_field_get_i32(element))));

            if (snprintf_ret < 0 || snprintf_ret >= sizeof(buf)) {
                return -1;
            }

            if (_buffer_check_resize(buffer, snprintf_ret) != 0) {
                return -1;
            }

            memcpy(buffer->offset, buf, snprintf_ret);
            buffer->offset += snprintf_ret;

            break;
        }
        case BLOB_FIELD_FLOAT64: {
            char buf[64];
            const int snprintf_ret = snprintf(buf, sizeof(buf), "%Le", unpack754_64(orange_blob_field_get_i64(element)));

            if (snprintf_ret < 0 || snprintf_ret >= sizeof(buf)) {
                return -1;
            }

            if (_buffer_check_resize(buffer, snprintf_ret) != 0) {
                return -1;
            }

            memcpy(buffer->offset, buf, snprintf_ret);
            buffer->offset += snprintf_ret;

            break;
        }
        case BLOB_FIELD_TABLE: {
            if (_buffer_check_resize(buffer, 1) != 0) {
                return -1;
            }

            *(buffer->offset++) = '{';

            bool comma = false;

            const struct orange_blob_field * key = NULL;
            const struct orange_blob_field * value = NULL;

            orange_blob_field_for_each_kv(element, key, value) {
                if (orange_blob_field_get_type(key) != BLOB_FIELD_STRING) {
                    return -1;
                }

                if (_buffer_check_resize(buffer, orange_blob_field_data_len(key) + 4) != 0) {
                    return -1;
                }

                if (comma) {
                    *(buffer->offset++) = ',';
                }

                *(buffer->offset++) = '"';
                _buffer_escape_string(buffer, orange_blob_field_get_string(key));
                *(buffer->offset++) = '"';
                *(buffer->offset++) = ':';

                if (_buffer_add_element(buffer, value) != 0) {
                    return -1;
                }

                comma = true;
            }

            if (_buffer_check_resize(buffer, 1) != 0) {
                return -1;
            }

            *(buffer->offset++) = '}';

            break;
        }
        case BLOB_FIELD_ARRAY: {
            if (_buffer_check_resize(buffer, 1) != 0) {
                return -1;
            }

            *(buffer->offset++) = '[';

            bool comma = false;

            const struct orange_blob_field * item = NULL;

            orange_blob_field_for_each_child(element, item) {
                if (comma) {
                    if (_buffer_check_resize(buffer, 1) != 0) {
                        return -1;
                    }

                    *(buffer->offset++) = ',';
                }

                if (_buffer_add_element(buffer, item) != 0) {
                    return -1;
                }

                comma = true;
            }

            if (_buffer_check_resize(buffer, 1) != 0) {
                return -1;
            }

            *(buffer->offset++) = ']';

            break;
        }
        default: {
            *(buffer->offset++) = 'n';
            *(buffer->offset++) = 'u';
            *(buffer->offset++) = 'l';
            *(buffer->offset++) = 'l';

            break;
        }
    }

    return 0;
}

int orange_blob_field_to_json_fast(const struct orange_blob_field * blob, char ** out_json, size_t * out_length) {
    struct json_buffer buffer = { 0 };

    buffer.size = 512;
    buffer.buffer = calloc(1, buffer.size);
    if (buffer.buffer == NULL) {
        return -1;
    }
    buffer.offset = buffer.buffer;

    if (_buffer_add_element(&buffer, blob) != 0) {
        free(buffer.buffer);
        return -1;
    }

    if (_buffer_check_resize(&buffer, 1) != 0) {
        return -1;
    }

    *out_length = (size_t)(buffer.offset - buffer.buffer);

    *(buffer.offset++) = '\0';
    *out_json = buffer.buffer;

    return 0;
}
