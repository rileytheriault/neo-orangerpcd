//
// Created by Riley J. Theriault (she/her) on 11/18/26.
// Email: rileyjtheriault@gmail.com
//

#include "blobpack/orange_blob_json_enc.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "internal.h"
#include "crypto/sha256.h"

struct json_buffer {
    char * buffer;
    char * offset;
    size_t size;
    ssize_t indent;
    size_t indent_chars;
};

enum formatting_level {
    FORMATTING_NONE = -2,
    FORMATTING_SPACE = -1,
    FORMATTING_INDENT = 0
};

static const char hex_characters[] = "0123456789abcdef";

enum encode_char_type {
    CHAR_TYPE_NORMAL = 0,
    CHAR_TYPE_UTF_1_BYTE = 1,
    CHAR_TYPE_UTF_2_BYTE = 2,
    CHAR_TYPE_UTF_3_BYTE = 3,
    CHAR_TYPE_UTF_4_BYTE = 4,
    CHAR_TYPE_NUL = 5,
    CHAR_TYPE_INVAL = 6
};

static const char encoder_lut[256] = {
    /* 0x00 - 0x0f */ CHAR_TYPE_NUL, 1, 1, 1, 1, 1, 1, 1, 'b', 't', 'n', 1, 'f', 'r', 1, 1,
    /* 0x10 - 0x1f */ 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    /* 0x20 - 0x2f */ 0, 0, '"', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x30 - 0x3f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x40 - 0x4f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x50 - 0x5f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, '\\', 0, 0, 0,
    /* 0x60 - 0x6f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x70 - 0x7f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x80 - 0x8f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x90 - 0x9f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0xa0 - 0xaf */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0xb0 - 0xbf */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0xc0 - 0xcf */ 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    /* 0xd0 - 0xdf */ 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2, 2,
    /* 0xe0 - 0xef */ 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3, 3,
    /* 0xf0 - 0xff */ 4, 4, 4, 4, 4, 4, 4, 4, 6, 6, 6, 6, 6, 6, 0, 0
};

const char g_numeric_encoder_lut[200] = "00102030405060708090011121314151617181910212223242526272829203132333435363738393041424344454647484940515253545556575859506162636465666768696071727374757677787970818283848586878889809192939495969798999";

static int _buffer_check_resize(struct json_buffer * buffer, const size_t attr_len) {
    if (buffer->buffer + buffer->size <= buffer->offset + attr_len) {
        const size_t offset = (size_t)(buffer->offset - buffer->buffer);
        buffer->size += attr_len;
        buffer->size <<= 1;
        char * new_buffer = realloc(buffer->buffer, buffer->size);
        if (new_buffer == NULL) {
            return -1;
        }
        buffer->buffer = new_buffer;
        buffer->offset = buffer->buffer + offset;
    }
    return 0;
}

static void _buffer_add_u16_escape(struct json_buffer * buffer, const uint16_t val) {
    *(buffer->offset++) = '\\';
    *(buffer->offset++) = 'u';
    *(buffer->offset++) = hex_characters[(val >> 12) & 0x0f];
    *(buffer->offset++) = hex_characters[(val >> 8) & 0x0f];
    *(buffer->offset++) = hex_characters[(val >> 4) & 0x0f];
    *(buffer->offset++) = hex_characters[val & 0x0f];
}

static int _buffer_escape_string(struct json_buffer * buffer, const char * str, const char * end) {
    while (str <= end) {
        const uint8_t c = (uint8_t)(*str);
        const char lut = encoder_lut[c];

        switch (lut) {
            case CHAR_TYPE_NORMAL: {
                *(buffer->offset++) = (char)(c);
                break;
            }
            case CHAR_TYPE_UTF_1_BYTE: {
                *(buffer->offset++) = '\\';
                *(buffer->offset++) = 'u';
                *(buffer->offset++) = '0';
                *(buffer->offset++) = '0';
                *(buffer->offset++) = hex_characters[(c & 0xf0) >> 4];
                *(buffer->offset++) = hex_characters[c & 0x0f];
                break;
            }
            case CHAR_TYPE_UTF_2_BYTE: {
                if (str + 1 > end) {
                    return -1;
                }

                const uint8_t b1 = *(uint8_t *)(str + 1);
                if ((b1 & 0xc0) != 0x80) {
                    return -1;
                }

                const uint32_t cp = (((uint32_t)(c & 0x1f)) << 6) | (uint32_t)(b1 & 0x3f);
                if (cp < 0x80u) {
                    return -1;
                }

                _buffer_add_u16_escape(buffer, (uint16_t)(cp));
                str += 2;
                continue;
            }
            case CHAR_TYPE_UTF_3_BYTE: {
                if (str + 2 > end) {
                    return -1;
                }

                const uint8_t b1 = *(uint8_t *)(str + 1);
                const uint8_t b2 = *(uint8_t *)(str + 2);
                if (((b1 & 0xc0) != 0x80) || ((b2 & 0xc0) != 0x80)) {
                    return -1;
                }

                const uint32_t cp = (((uint32_t)(c & 0x0f)) << 12) |
                                    (((uint32_t)(b1 & 0x3f)) << 6) |
                                    ((uint32_t)(b2 & 0x3f));
                if (cp < 0x0800u || (cp >= 0xd800u && cp <= 0xdfffu)) {
                    return -1;
                }

                _buffer_add_u16_escape(buffer, (uint16_t)(cp));
                str += 3;
                continue;
            }
            case CHAR_TYPE_UTF_4_BYTE: {
                if (str + 3 > end) {
                    return -1;
                }

                const uint8_t b1 = (uint8_t)(*(str + 1));
                const uint8_t b2 = (uint8_t)(*(str + 2));
                const uint8_t b3 = (uint8_t)(*(str + 3));
                if ((((b1 & 0xc0) != 0x80) || ((b2 & 0xc0) != 0x80)) || ((b3 & 0xc0) != 0x80)) {
                    return -1;
                }

                const uint32_t cp = (((uint32_t)(c & 0x07)) << 18) |
                                    (((uint32_t)(b1 & 0x3f)) << 12) |
                                    (((uint32_t)(b2 & 0x3f)) << 6) |
                                    (((uint32_t)(b3 & 0x3f)));
                if (cp < 0x10000u || cp > 0x10ffffu) {
                    return -1;
                }

                _buffer_add_u16_escape(buffer, (uint16_t)(cp));
                _buffer_add_u16_escape(buffer, (uint16_t)(cp));
                str += 4;
                continue;
            }
            case CHAR_TYPE_NUL: {
                return 0;
            }
            case CHAR_TYPE_INVAL: {
                return -1;
            }
            default: {
                *(buffer->offset++) = '\\';
                *(buffer->offset++) = lut;
                break;
            }
        }

        str++;
    }

    return -1;
}

static void _buffer_append_uint(struct json_buffer * buffer, uint64_t n) {
    char * start = buffer->offset;

    while (n >= 100) {
        const uint64_t q = n / 100;
        const char * lut_pos = g_numeric_encoder_lut + (size_t)(n - q * 100) * 2;
        n = q;
        memcpy(buffer->offset, lut_pos, 2);
        buffer->offset += 2;
    }

    if (n < 10) {
        *(buffer->offset++) = (char)('0' + n);
    } else {
        const char * lut_pos = g_numeric_encoder_lut + (size_t)(n) * 2;
        memcpy(buffer->offset, lut_pos, 2);
        buffer->offset += 2;
    }

    char * end = buffer->offset - 1;
    while (end > start) {
        const char tmp = *end;
        *(end--) = *start;
        *(start++) = tmp;
    }
}

static void _buffer_append_int(struct json_buffer * buffer, const int64_t s) {
    uint64_t n = (s < 0) ? -s : s;
    char * start = buffer->offset;

    while (n >= 100) {
        const uint64_t q = n / 100;
        const char * lut_pos = g_numeric_encoder_lut + (size_t)(n - q * 100) * 2;
        n = q;
        memcpy(buffer->offset, lut_pos, 2);
        buffer->offset += 2;
    }

    if (n < 10) {
        *(buffer->offset++) = (char)('0' + n);
    } else {
        const char * lut_pos = g_numeric_encoder_lut + (size_t)(n) * 2;
        memcpy(buffer->offset, lut_pos, 2);
        buffer->offset += 2;
    }

    if (s < 0) {
        *(buffer->offset++) = '-';
    }

    char * end = buffer->offset - 1;
    while (end > start) {
        const char tmp = *end;
        *(end--) = *start;
        *(start++) = tmp;
    }
}

static int _buffer_add_indent(struct json_buffer * buffer) {
    if (buffer->indent < FORMATTING_INDENT) {
        return 0;
    }
    if (_buffer_check_resize(buffer, buffer->indent + 1) != 0) {
        return -1;
    }
    *(buffer->offset++) = '\n';
    const uint64_t spaces = 0x2020202020202020; // '        '
    size_t rem = buffer->indent;
    for (; rem >= sizeof(spaces); rem -= sizeof(spaces)) {
        memcpy(buffer->offset, &spaces, sizeof(spaces));
        buffer->offset += sizeof(spaces);
    }
    memcpy(buffer->offset, &spaces, rem);
    buffer->offset += rem;
    return 0;
}

static int _buffer_add_element(struct json_buffer * buffer, const struct orange_blob_field * element) {
    switch (orange_blob_field_type(element)) {
        case ORANGE_BLOB_FIELD_STRING: {
            const size_t length = orange_blob_field_data_length(element);
            if (_buffer_check_resize(buffer, length * 6 + 2) != 0) {
                return -1;
            }

            *(buffer->offset++) = '"';

            const char * string = orange_blob_field_get_string(element);
            if (_buffer_escape_string(buffer, string, string + length) != 0) {
                return -1;
            }

            *(buffer->offset++) = '"';

            break;
        }
        case ORANGE_BLOB_FIELD_ARRAY: {
            if (!orange_blob_field_flag(element)) {
                return -1;
            }

            if (_buffer_check_resize(buffer, 1) != 0) {
                return -1;
            }

            *(buffer->offset++) = '[';
            if (orange_blob_field_data_length(element) > 0) {
                buffer->indent += buffer->indent_chars;
                if (_buffer_add_indent(buffer) != 0) {
                    return -1;
                }

                bool comma = false;
                const struct orange_blob_field * item = NULL;
                orange_blob_field_for_each_child(element, item) {
                    if (buffer->indent >= FORMATTING_SPACE) {
                        if (comma) {
                            if (_buffer_check_resize(buffer, 2) != 0) {
                                return -1;
                            }
                            const char str[] = ", ";
                            memcpy(buffer->offset, str, sizeof(str) - 1);
                            buffer->offset += sizeof(str) - 1;
                            if (_buffer_add_indent(buffer) != 0) {
                                return -1;
                            }
                        }
                        if (_buffer_add_element(buffer, item) != 0) {
                            return -1;
                        }
                    } else {
                        if (comma) {
                            if (_buffer_check_resize(buffer, 1) != 0) {
                                return -1;
                            }
                            *(buffer->offset++) = ',';
                        }
                        if (_buffer_add_element(buffer, item) != 0) {
                            return -1;
                        }
                    }
                    comma = true;
                }
                buffer->indent -= buffer->indent_chars;
                if (_buffer_add_indent(buffer) != 0) {
                    return -1;
                }
            }

            if (_buffer_check_resize(buffer, 1) != 0) {
                return -1;
            }

            *(buffer->offset++) = ']';

            break;
        }
        case ORANGE_BLOB_FIELD_TABLE: {
            if (!orange_blob_field_flag(element)) {
                return -1;
            }

            if (_buffer_check_resize(buffer, 1) != 0) {
                return -1;
            }

            *(buffer->offset++) = '{';
            if (orange_blob_field_data_length(element) > 0) {
                buffer->indent += buffer->indent_chars;
                if (_buffer_add_indent(buffer) != 0) {
                    return -1;
                }

                bool comma = false;
                const struct orange_blob_field * key = NULL;
                const struct orange_blob_field * value = NULL;
                orange_blob_field_for_each_kv(element, key, value) {
                    if (orange_blob_field_type(key) != ORANGE_BLOB_FIELD_STRING) {
                        return -1;
                    }

                    const size_t key_len = orange_blob_field_data_length(key);
                    if (_buffer_check_resize(buffer, key_len * 6 + 6) != 0) {
                        return -1;
                    }

                    const char * string = orange_blob_field_get_string(key);

                    if (buffer->indent >= FORMATTING_SPACE) {
                        if (comma) {
                            const char str[] = ", ";
                            memcpy(buffer->offset, str, sizeof(str) - 1);
                            buffer->offset += sizeof(str) - 1;
                            if (_buffer_add_indent(buffer) != 0) {
                                return -1;
                            }
                            *(buffer->offset++) = '"';
                        } else {
                            *(buffer->offset++) = '"';
                        }
                        if (_buffer_escape_string(buffer, string, string + key_len) != 0) {
                            return -1;
                        }
                        const char str[] = "\": ";
                        memcpy(buffer->offset, str, sizeof(str) - 1);
                        buffer->offset += sizeof(str) - 1;
                        if (_buffer_add_element(buffer, value) != 0) {
                            return -1;
                        }
                    } else {
                        if (comma) {
                            const char str[] = ",\"";
                            memcpy(buffer->offset, str, sizeof(str) - 1);
                            buffer->offset += sizeof(str) - 1;
                        } else {
                            *(buffer->offset++) = '"';
                        }
                        if (_buffer_escape_string(buffer, string, string + key_len) != 0) {
                            return -1;
                        }
                        const char str[] = "\":";
                        memcpy(buffer->offset, str, sizeof(str) - 1);
                        buffer->offset += sizeof(str) - 1;
                        if (_buffer_add_element(buffer, value) != 0) {
                            return -1;
                        }
                    }

                    comma = true;
                }

                buffer->indent -= buffer->indent_chars;
                if (_buffer_add_indent(buffer) != 0) {
                    return -1;
                }
            }

            if (_buffer_check_resize(buffer, 1) != 0) {
                return -1;
            }

            *(buffer->offset++) = '}';

            break;
        }
        case ORANGE_BLOB_FIELD_INT8: {
            if (_buffer_check_resize(buffer, 8) != 0) {
                return -1;
            }

            if (orange_blob_field_flag(element)) {
                _buffer_append_uint(buffer, orange_blob_field_get_u8(element));
            } else {
                _buffer_append_int(buffer, orange_blob_field_get_i8(element));
            }

            break;
        }
        case ORANGE_BLOB_FIELD_INT16: {
            if (_buffer_check_resize(buffer, 12) != 0) {
                return -1;
            }

            if (orange_blob_field_flag(element)) {
                _buffer_append_uint(buffer, orange_blob_field_get_u16(element));
            } else {
                _buffer_append_int(buffer, orange_blob_field_get_i16(element));
            }

            break;
        }
        case ORANGE_BLOB_FIELD_INT32: {
            if (_buffer_check_resize(buffer, 16) != 0) {
                return -1;
            }

            if (orange_blob_field_flag(element)) {
                _buffer_append_uint(buffer, orange_blob_field_get_u32(element));
            } else {
                _buffer_append_int(buffer, orange_blob_field_get_i32(element));
            }

            break;
        }
        case ORANGE_BLOB_FIELD_INT64: {
            if (_buffer_check_resize(buffer, 32) != 0) {
                return -1;
            }

            if (orange_blob_field_flag(element)) {
                _buffer_append_uint(buffer, orange_blob_field_get_u64(element));
            } else {
                _buffer_append_int(buffer, orange_blob_field_get_i64(element));
            }

            break;
        }
        case ORANGE_BLOB_FIELD_FLOAT32: {
            if (_buffer_check_resize(buffer, 32) != 0) {
                return -1;
            }

            const int snprintf_ret = snprintf(buffer->offset, 32, "%.9g", (double)(orange_blob_field_get_f32(element)));
            if (snprintf_ret < 0 || snprintf_ret >= 32) {
                return -1;
            }

            buffer->offset += snprintf_ret;

            break;
        }
        case ORANGE_BLOB_FIELD_FLOAT64: {
            if (_buffer_check_resize(buffer, 64) != 0) {
                return -1;
            }

            const int snprintf_ret = snprintf(buffer->offset, 64, "%0.17g", orange_blob_field_get_f64(element));
            if (snprintf_ret < 0 || snprintf_ret >= 64) {
                return -1;
            }

            buffer->offset += snprintf_ret;

            break;
        }
        case ORANGE_BLOB_FIELD_BOOL: {
            if (_buffer_check_resize(buffer, 5) != 0) {
                return -1;
            }

            if (orange_blob_field_get_bool(element)) {
                *(buffer->offset++) = 't';
                *(buffer->offset++) = 'r';
                *(buffer->offset++) = 'u';
                *(buffer->offset++) = 'e';
            } else {
                *(buffer->offset++) = 'f';
                *(buffer->offset++) = 'a';
                *(buffer->offset++) = 'l';
                *(buffer->offset++) = 's';
                *(buffer->offset++) = 'e';
            }

            break;
        }
        case ORANGE_BLOB_FIELD_NULL: {
            if (_buffer_check_resize(buffer, 4) != 0) {
                return -1;
            }

            *(buffer->offset++) = 'n';
            *(buffer->offset++) = 'u';
            *(buffer->offset++) = 'l';
            *(buffer->offset++) = 'l';

            break;
        }
        default: {
            ERROR("Invalid field!\n");
            return -1;
        }
    }

    return 0;
}

int orange_blob_field_to_json(const struct orange_blob_field * field, char ** out_json, size_t * out_length) {
    struct json_buffer buffer = { 0 };

    const size_t blob_size = orange_blob_field_data_length(field);
    buffer.size = blob_size > 256 ? blob_size : 256;
    buffer.buffer = malloc(buffer.size);
    if (buffer.buffer == NULL) {
        return -1;
    }
    buffer.offset = buffer.buffer;
    buffer.indent = -2;
    buffer.indent_chars = 0;

    if (_buffer_add_element(&buffer, field) != 0) {
        sha256_explicit_bzero(buffer.buffer, buffer.size);
        free(buffer.buffer);
        return -1;
    }

    if (_buffer_check_resize(&buffer, 1) != 0) {
        sha256_explicit_bzero(buffer.buffer, buffer.size);
        free(buffer.buffer);
        return -1;
    }

    *out_length = (size_t)(buffer.offset - buffer.buffer);

    *(buffer.offset) = '\0';
    *out_json = buffer.buffer;

    return 0;
}

int orange_blob_field_to_formatted_json(const struct orange_blob_field * field, const size_t indent,
                                        char ** out_json, size_t * out_length) {
    struct json_buffer buffer = { 0 };

    const size_t blob_size = orange_blob_field_data_length(field);
    buffer.size = blob_size > 256 ? blob_size : 256;
    buffer.buffer = malloc(buffer.size);
    if (buffer.buffer == NULL) {
        return -1;
    }
    buffer.offset = buffer.buffer;
    buffer.indent = indent == 0 ? FORMATTING_SPACE : FORMATTING_INDENT;
    buffer.indent_chars = indent;

    if (_buffer_add_element(&buffer, field) != 0) {
        sha256_explicit_bzero(buffer.buffer, buffer.size);
        free(buffer.buffer);
        return -1;
    }

    if (_buffer_check_resize(&buffer, 1) != 0) {
        sha256_explicit_bzero(buffer.buffer, buffer.size);
        free(buffer.buffer);
        return -1;
    }

    *out_length = (size_t)(buffer.offset - buffer.buffer);

    *(buffer.offset) = '\0';
    *out_json = buffer.buffer;

    return 0;
}

