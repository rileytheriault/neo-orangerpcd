//
// Created by Riley J. Theriault (she/her) on 11/18/26.
// Email: rileyjtheriault@gmail.com
//

#include "blobpack/orange_blob_json_dec.h"

#include <errno.h>
#include <stdlib.h>

#include "config.h"
#include "crypto/sha256.h"

struct decode_state {
    const char * current;
    const char * end;

    char * buffer;
    char * offset;

    struct orange_blob * blob;
    size_t depth;
    uint8_t error;
};

#define CHAR_TYPE_NUMERIC_OR_DECIMAL 0x80

enum decode_char_type {
    CHAR_TYPE_INVALID = 0,
    CHAR_TYPE_NUM = CHAR_TYPE_NUMERIC_OR_DECIMAL + 1,
    CHAR_TYPE_DECIMAL = CHAR_TYPE_NUMERIC_OR_DECIMAL + 2,
    CHAR_TYPE_MINUS = 3,
    CHAR_TYPE_QUOTE = 4,
    CHAR_TYPE_LBRACKET = 5,
    CHAR_TYPE_RBRACKET = 6,
    CHAR_TYPE_COMMA = 7,
    CHAR_TYPE_LBRACE = 8,
    CHAR_TYPE_RBRACE = 9,
    CHAR_TYPE_COLON = 10,
    CHAR_TYPE_T = 11,
    CHAR_TYPE_F = 12,
    CHAR_TYPE_N = 13,
    CHAR_TYPE_WHITESPACE = 14
};

enum decode_error {
    HEAP_ALLOC_FAIL = 0,
    INVALID_STRING_CHAR = 1,
    INVALID_ESCAPE_CHAR = 2,
    UNPAIRED_HIGH_SURROGATE = 3,
    UNPAIRED_LOW_SURROGATE = 4,
    INVALID_UNICODE_ESC_HEX = 5,
    DOUBLE_OVERFLOW = 6,
    DEPTH_LIMIT_EXCEEDED = 7,
    INVALID_ELEMENT_START = 8,
    INVALID_NULL_ELEMENT = 9,
    INVALID_FALSE_ELEMENT = 10,
    INVALID_TRUE_ELEMENT = 11,
    EXPECTED_NUMERIC = 12,
    MISSING_COMMA_IN_ARRAY = 13,
    MISSING_COMMA_IN_OBJECT = 14,
    MISSING_COLON_IN_OBJECT = 15,
    OBJECT_KEY_NOT_STRING = 16
};

static const uint8_t decoder_lut[256] = {
    /* 0x00 - 0x0f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, CHAR_TYPE_WHITESPACE, CHAR_TYPE_WHITESPACE, 0, 0, CHAR_TYPE_WHITESPACE, 0, 0,
    /* 0x10 - 0x1f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x20 - 0x2f */ CHAR_TYPE_WHITESPACE, 0, CHAR_TYPE_QUOTE, 0, 0, 0, 0, 0, 0, 0, 0, 0, CHAR_TYPE_COMMA, CHAR_TYPE_MINUS, CHAR_TYPE_DECIMAL, 0,
    /* 0x30 - 0x3f */ CHAR_TYPE_NUM, CHAR_TYPE_NUM, CHAR_TYPE_NUM, CHAR_TYPE_NUM, CHAR_TYPE_NUM, CHAR_TYPE_NUM, CHAR_TYPE_NUM, CHAR_TYPE_NUM, CHAR_TYPE_NUM, CHAR_TYPE_NUM, CHAR_TYPE_COLON, 0, 0, 0, 0, 0,
    /* 0x40 - 0x4f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x50 - 0x5f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, CHAR_TYPE_LBRACKET, 0, CHAR_TYPE_RBRACKET, 0, 0,
    /* 0x60 - 0x6f */ 0, 0, 0, 0, 0, CHAR_TYPE_DECIMAL, CHAR_TYPE_F, 0, 0, 0, 0, 0, 0, 0, CHAR_TYPE_N, 0,
    /* 0x70 - 0x7f */ 0, 0, 0, 0, CHAR_TYPE_T, 0, 0, 0, 0, 0, 0, CHAR_TYPE_LBRACE, 0, CHAR_TYPE_RBRACE, 0, 0,
    /* 0x80 - 0x8f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x90 - 0x9f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0xa0 - 0xaf */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0xb0 - 0xbf */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0xc0 - 0xcf */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0xd0 - 0xdf */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0xe0 - 0xef */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0xf0 - 0xff */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};

enum string_decode_char_type {
    STR_CHAR_TYPE_NORMAL = 0,
    STR_CHAR_TYPE_INVALID = 1,
    STR_CHAR_TYPE_QUOTE = 2,
    STR_CHAR_TYPE_BACKSLASH = 3
};

static const uint8_t string_decoder_lut[256] = {
    /* 0x00 - 0x0f */ 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    /* 0x10 - 0x1f */ 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1,
    /* 0x20 - 0x2f */ 0, 0, STR_CHAR_TYPE_QUOTE, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x30 - 0x3f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x40 - 0x4f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x50 - 0x5f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, STR_CHAR_TYPE_BACKSLASH, 0, 0, 0,
    /* 0x60 - 0x6f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x70 - 0x7f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x80 - 0x8f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x90 - 0x9f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0xa0 - 0xaf */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0xb0 - 0xbf */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0xc0 - 0xcf */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0xd0 - 0xdf */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0xe0 - 0xef */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0xf0 - 0xff */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};

enum escape_char_type {
    ESCAPE_CHAR_INVALID = 0,
    ESCAPE_CHAR_UNICODE = 1
};

static const char escape_decoder_lut[256] = {
    /* 0x00 - 0x0f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x10 - 0x1f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x20 - 0x2f */ 0, 0, '"', 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, '/',
    /* 0x30 - 0x3f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x40 - 0x4f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x50 - 0x5f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, '\\', 0, 0, 0,
    /* 0x60 - 0x6f */ 0, 0, '\b', 0, 0, 0, '\f', 0, 0, 0, 0, 0, 0, 0, '\n', 0,
    /* 0x70 - 0x7f */ 0, 0, '\r', 0, '\t', ESCAPE_CHAR_UNICODE, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x80 - 0x8f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x90 - 0x9f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0xa0 - 0xaf */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0xb0 - 0xbf */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0xc0 - 0xcf */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0xd0 - 0xdf */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0xe0 - 0xef */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0xf0 - 0xff */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};

static int _parse_hex4(struct decode_state * state, uint16_t * out) {
    if ((size_t)(state->end - state->current) < 4) {
        return -1;
    }

    uint16_t val = 0;
    for (size_t i = 0; i < 4; ++i) {
        const uint8_t c = (uint8_t)(*(state->current++));
        uint8_t nib;

        if (c >= '0' && c <= '9') {
            nib = (uint8_t)(c - '0');
        } else if (c >= 'a' && c <= 'f') {
            nib = (uint8_t)(c - 'a' + 10);
        } else if (c >= 'A' && c <= 'F') {
            nib = (uint8_t)(c - 'A' + 10);
        } else {
            return -1;
        }

        val = val << 4 | (uint16_t)(nib);
    }

    *out = val;

    return 0;
}

static int _encode_utf8(const uint32_t cp, char * dst) {
    if (cp <= 0x7fu) {
        dst[0] = (char)(cp);
        return 1;
    }

    if (cp <= 0x7ffu) {
        dst[0] = (char)(0xc0 | (cp >> 6));
        dst[1] = (char)(0x80 | (cp & 0x3f));
        return 2;
    }

    if (cp <= 0xffffu) {
        dst[0] = (char)(0xe0 | (cp >> 12));
        dst[1] = (char)(0x80 | ((cp >> 6) & 0x3f));
        dst[2] = (char)(0x80 | (cp & 0x3f));
        return 3;
    }

    dst[0] = (char)(0xf0 | (cp >> 18));
    dst[1] = (char)(0x80 | ((cp >> 12) & 0x3f));
    dst[2] = (char)(0x80 | ((cp >> 6) & 0x3f));
    dst[3] = (char)(0x80 | (cp & 0x3f));
    return 4;
}

static int _decode_string(struct decode_state * state) {
    while (true) {
        const uint8_t c = (uint8_t)(*(state->current++));

        switch (string_decoder_lut[c]) {
            case STR_CHAR_TYPE_NORMAL: {
                *(state->offset++) = (char)(c);
                break;
            }
            case STR_CHAR_TYPE_BACKSLASH: {
                const char esc = escape_decoder_lut[(uint8_t)(*(state->current++))];

                switch (esc) {
                    case ESCAPE_CHAR_INVALID: {
                        state->error = INVALID_ESCAPE_CHAR;
                        return -1;
                    }
                    case ESCAPE_CHAR_UNICODE: {
                        uint16_t code = 0;
                        if (_parse_hex4(state, &code) != 0) {
                            state->error = INVALID_UNICODE_ESC_HEX;
                            return -1;
                        }

                        uint32_t cp = (uint32_t)(code);

                        if (code >= 0xd800u && code <= 0xdbffu) {
                            if ((size_t)(state->end - state->current) < 2 ||
                                *state->current != '\\' || *(state->current + 1) != 'u') {
                                state->error = UNPAIRED_HIGH_SURROGATE;
                                return -1;
                            }
                            state->current += 2;

                            uint16_t low = 0;
                            if (_parse_hex4(state, &low) != 0) {
                                state->error = INVALID_UNICODE_ESC_HEX;
                                return -1;
                            }

                            if (low < 0xdc00u || low > 0xdfffu) {
                                state->error = UNPAIRED_HIGH_SURROGATE;
                                return -1;
                            }

                            cp = 0x10000u + (((uint32_t)(code - 0xd800u) << 10) | (uint32_t)(low - 0xdc00u));
                        } else if (code >= 0xdc00u && code <= 0xdfffu) {
                            state->error = UNPAIRED_LOW_SURROGATE;
                            return -1;
                        }

                        state->offset += _encode_utf8(cp, state->offset);

                        break;
                    }
                    default: {
                        *(state->offset++) = esc;
                        break;
                    }
                }

                break;
            }
            case STR_CHAR_TYPE_QUOTE: {
                return 0;
            }
            default: {
                state->error = INVALID_STRING_CHAR;
                return -1;
            }
        }
    }
}

#define REPEAT_17(x) { x(0) x(1) x(2) x(3) x(4) x(5) x(6) x(7) x(8) x(9) x(10) x(11) x(12) x(13) x(14) x(15) x(16) }

static int _decode_numeric(struct decode_state * state, const uint64_t sign) {
    const char * start = state->current;
    char ch = *state->current;
    uint64_t ull = (uint64_t)(ch - 0x30);

    uint8_t c;
#define PARSE_NUMERIC(x) \
    ch = *(++state->current); \
    if ((c = decoder_lut[(uint8_t)(ch)]) == CHAR_TYPE_NUM) ull = (uint64_t)(ch - 0x30) + ull * 10; \
    else goto numeric_end;

    REPEAT_17(PARSE_NUMERIC)

#undef PARSE_NUMERIC

    ch = *(++state->current);
    if ((c = decoder_lut[(uint8_t)(ch)]) == CHAR_TYPE_NUM) {
        uint64_t n = (uint64_t)(ch - 0x30);
        ull = n + ull * 10;
        if (sign) {
            if (ull > (uint64_t)(INT64_MIN)) {
                goto decode_real;
            }
            if (decoder_lut[(uint8_t)(*(++state->current))] & CHAR_TYPE_NUMERIC_OR_DECIMAL) {
                goto decode_real;
            }
            goto int64;
        }

        ch = *(++state->current);
        if ((c = decoder_lut[(uint8_t)(ch)]) == CHAR_TYPE_NUM) {
            if (sign) {
                goto decode_real;
            }
            n = (uint64_t)(ch - 0x30);
            if (sign && ull >= (UINT64_MAX / 10) &&
                (ull != (UINT64_MAX / 10) ||
                n > ((UINT64_MAX % 10)))) {
                goto decode_real;
            }
            if (decoder_lut[(uint8_t)(*(++state->current))] & CHAR_TYPE_NUMERIC_OR_DECIMAL) {
                goto decode_real;
            }
            ull = n + ull * 10;
            return orange_blob_put_u64(state->blob, ull) == NULL;
        }

        if (c == CHAR_TYPE_DECIMAL) {
            goto decode_real;
        }

        if (ull > INT64_MAX) {
            return orange_blob_put_u64(state->blob, ull) == NULL;
        }
    }

numeric_end:
    if (c == CHAR_TYPE_DECIMAL) {
decode_real:
        errno = 0;
        const double d = strtod(sign ? start - 1 : start, (char **)(&state->current));
        if (errno == ERANGE) {
            state->error = DOUBLE_OVERFLOW;
            return -1;
        }

        return orange_blob_put_f64(state->blob, d) == NULL;
    }
    if (ull > INT32_MAX + sign) {
int64:
        return orange_blob_put_i64(state->blob, (int64_t)(sign ? ~ull + 1 : ull)) == NULL;
    }
    const int32_t i = (int32_t)(sign ? ~ull + 1 : ull);
    return orange_blob_put_i32(state->blob, i) == NULL;
}

static int _decode(struct decode_state * state) {
    uint8_t c;

    for (c = decoder_lut[(uint8_t)(*state->current)]; c == CHAR_TYPE_WHITESPACE;) {
        state->current++;
        c = decoder_lut[(uint8_t)(*state->current)];
    }

    switch (c) {
        case CHAR_TYPE_QUOTE: {
            state->current++;

            if (_decode_string(state) != 0) {
                return -1;
            }

            if (orange_blob_put_string_section(state->blob, state->buffer, state->offset) == NULL) {
                return -1;
            }

            state->offset = state->buffer;

            break;
        }
        case CHAR_TYPE_MINUS: {
            if (decoder_lut[(uint8_t)(*(++state->current))] != CHAR_TYPE_NUM) {
                state->error = EXPECTED_NUMERIC;
                return -1;
            }

            if (_decode_numeric(state, 1) != 0) {
                return -1;
            }

            break;
        }
        case CHAR_TYPE_NUM: {
            if (_decode_numeric(state, 0) != 0) {
                return -1;
            }

            break;
        }
        case CHAR_TYPE_LBRACKET: {
            state->current++;

            const orange_blob_offset_t array = orange_blob_open_array(state->blob);
            if (array == ORANGE_BLOB_INVALID_OFFSET) {
                return -1;
            }

            for (c = decoder_lut[(uint8_t)(*state->current)]; c == CHAR_TYPE_WHITESPACE;) {
                state->current++;
                c = decoder_lut[(uint8_t)(*state->current)];
            }

            if (c == CHAR_TYPE_RBRACKET) {
                state->current++;
                goto close_array;
            }

            while (true) {
                if (++state->depth >= ORANGE_JSON_DECODE_DEPTH_LIMIT) {
                    state->error = DEPTH_LIMIT_EXCEEDED;
                    return -1;
                }

                if (_decode(state) != 0) {
                    return -1;
                }

                state->depth--;

                for (c = decoder_lut[(uint8_t)(*state->current)]; c == CHAR_TYPE_WHITESPACE;) {
                    state->current++;
                    c = decoder_lut[(uint8_t)(*state->current)];
                }

                if (c == CHAR_TYPE_RBRACKET) {
                    state->current++;
                    goto close_array;
                }

                if (c != CHAR_TYPE_COMMA) {
                    state->error = MISSING_COMMA_IN_ARRAY;
                    return -1;
                }
                state->current++;

                for (c = decoder_lut[(uint8_t)(*state->current)]; c == CHAR_TYPE_WHITESPACE;) {
                    state->current++;
                    c = decoder_lut[(uint8_t)(*state->current)];
                }
            }

close_array:
            orange_blob_close_array(state->blob, array);
            break;
        }
        case CHAR_TYPE_LBRACE: {
            state->current++;

            const orange_blob_offset_t table = orange_blob_open_table(state->blob);
            if (table == ORANGE_BLOB_INVALID_OFFSET) {
                return -1;
            }

            for (c = decoder_lut[(uint8_t)(*state->current)]; c == CHAR_TYPE_WHITESPACE;) {
                state->current++;
                c = decoder_lut[(uint8_t)(*state->current)];
            }

            if (c == CHAR_TYPE_RBRACE) {
                state->current++;
                goto close_table;
            }

            while (true) {
                if (c != CHAR_TYPE_QUOTE) {
                    state->error = OBJECT_KEY_NOT_STRING;
                    return -1;
                }
                state->current++;

                if (_decode_string(state) != 0) {
                    return -1;
                }

                if (orange_blob_put_string_section(state->blob, state->buffer, state->offset) == NULL) {
                    return -1;
                }

                state->offset = state->buffer;

                for (c = decoder_lut[(uint8_t)(*state->current)]; c == CHAR_TYPE_WHITESPACE;) {
                    state->current++;
                    c = decoder_lut[(uint8_t)(*state->current)];
                }

                if (c != CHAR_TYPE_COLON) {
                    state->error = MISSING_COLON_IN_OBJECT;
                    return -1;
                }
                state->current++;

                for (c = decoder_lut[(uint8_t)(*state->current)]; c == CHAR_TYPE_WHITESPACE;) {
                    state->current++;
                    c = decoder_lut[(uint8_t)(*state->current)];
                }

                state->depth++;
                if (state->depth >= ORANGE_JSON_DECODE_DEPTH_LIMIT) {
                    state->error = DEPTH_LIMIT_EXCEEDED;
                    return -1;
                }

                if (_decode(state) != 0) {
                    return -1;
                }

                state->depth--;

                for (c = decoder_lut[(uint8_t)(*state->current)]; c == CHAR_TYPE_WHITESPACE;) {
                    state->current++;
                    c = decoder_lut[(uint8_t)(*state->current)];
                }

                if (c == CHAR_TYPE_RBRACE) {
                    state->current++;
                    goto close_table;
                }

                if (c != CHAR_TYPE_COMMA) {
                    state->error = MISSING_COMMA_IN_OBJECT;
                    return -1;
                }
                state->current++;

                for (c = decoder_lut[(uint8_t)(*state->current)]; c == CHAR_TYPE_WHITESPACE;) {
                    state->current++;
                    c = decoder_lut[(uint8_t)(*state->current)];
                }
            }
close_table:
            orange_blob_close_table(state->blob, table);
            break;
        }
        case CHAR_TYPE_T: {
            state->current++;

            if (*(state->current++) != 'r') {
                goto invalid_true;
            }

            if (*(state->current++) != 'u') {
                goto invalid_true;
            }

            if (*(state->current++) != 'e') {
                goto invalid_true;
            }

            if (orange_blob_put_bool(state->blob, true) == NULL) {
                return -1;
            }

            break;
invalid_true:
            state->error = INVALID_TRUE_ELEMENT;
            return -1;
        }
        case CHAR_TYPE_F: {
            state->current++;

            if (*(state->current++) != 'a') {
                goto invalid_false;
            }

            if (*(state->current++) != 'l') {
                goto invalid_false;
            }

            if (*(state->current++) != 's') {
                goto invalid_false;
            }

            if (*(state->current++) != 'e') {
                goto invalid_false;
            }

            if (orange_blob_put_bool(state->blob, false) == NULL) {
                return -1;
            }

            break;
invalid_false:
            state->error = INVALID_FALSE_ELEMENT;
            return -1;
        }
        case CHAR_TYPE_N: {
            state->current++;

            if (*(state->current++) != 'u') {
                goto invalid_null;
            }

            if (*(state->current++) != 'l') {
                goto invalid_null;
            }

            if (*(state->current++) != 'l') {
                goto invalid_null;
            }

            if (orange_blob_put_null(state->blob) == NULL) {
                return -1;
            }

            break;
invalid_null:
            state->error = INVALID_NULL_ELEMENT;
            return -1;
        }
        default: {
            state->error = INVALID_ELEMENT_START;
            return -1;
        }
    }

    return 0;
}

static const char * _error_to_string(const enum decode_error error) {
    switch (error) {
        case HEAP_ALLOC_FAIL: return "Failed to allocate heap memory to resize blob";
        case INVALID_STRING_CHAR: return "Invalid character in string";
        case INVALID_ESCAPE_CHAR: return "Invalid escape character in string";
        case UNPAIRED_HIGH_SURROGATE: return "Unpaired high surrogate unicode escape in string";
        case UNPAIRED_LOW_SURROGATE: return "Unpaired low surrogate unicode escape in string";
        case INVALID_UNICODE_ESC_HEX: return "Invalid hex code unicode escape in string";
        case DOUBLE_OVERFLOW: return "Floating point value overflows a double";
        case DEPTH_LIMIT_EXCEEDED: return "JSON parse depth limit exceeded";
        case INVALID_ELEMENT_START: return "Invalid JSON element start";
        case INVALID_NULL_ELEMENT: return "Failed to parse null element";
        case INVALID_FALSE_ELEMENT: return "Failed to parse false element";
        case INVALID_TRUE_ELEMENT: return "Failed to parse true element";
        case EXPECTED_NUMERIC: return "Expected numeric character (0-9)";
        case MISSING_COMMA_IN_ARRAY: return "Expected comma or closing bracket after array element";
        case MISSING_COMMA_IN_OBJECT: return "Expected comma or closing brace after object pair";
        case MISSING_COLON_IN_OBJECT: return "Expected colon after key in object pair";
        case OBJECT_KEY_NOT_STRING: return "Expected string for object key";
        default: return "Unknown error";
    }
}

int orange_blob_put_json(struct orange_blob * blob, const char * json, const size_t json_len) {
    struct decode_state state = { 0 };

    state.buffer = malloc(json_len);
    if (state.buffer == NULL) {
        return -1;
    }
    state.offset = state.buffer;

    state.current = json;
    state.end = json + json_len;

    state.blob = blob;
    state.depth = 0;
    state.error = HEAP_ALLOC_FAIL;

    if (_decode(&state) != 0) {
        sha256_explicit_bzero(state.buffer, json_len);
        free(state.buffer);
        orange_blob_reset(blob);
        orange_blob_put_string(blob, _error_to_string(state.error));
        return 1;
    }

    sha256_explicit_bzero(state.buffer, json_len);
    free(state.buffer);

    for (uint8_t c = decoder_lut[(uint8_t)(*state.current)]; c == CHAR_TYPE_WHITESPACE;) {
        state.current++;
        c = decoder_lut[(uint8_t)(*state.current)];
    }

    if (state.current != state.end || *state.current != '\0') {
        orange_blob_reset(blob);
        orange_blob_put_string(blob, "Trailing garbage after JSON end!");
        return 1;
    }

    return 0;
}
