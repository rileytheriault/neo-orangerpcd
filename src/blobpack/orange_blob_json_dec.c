//
// Created by Riley J. Theriault (she/her) on 11/18/26.
// Email: rileyjtheriault@gmail.com
//

#include "orange_blob_json_dec.h"

#include <errno.h>
#include <stdlib.h>

#include "utils/crypto/sha256.h"

#include "config.h"

struct decode_state {
    const char * current;
    const char * end;

    char * buffer;
    char * offset;

    struct orange_blob * blob;
    size_t depth;
};

enum decode_char_type {
    CHAR_TYPE_INVALID = 0,
    CHAR_TYPE_NUMERIC = 1,
    CHAR_TYPE_DECIMAL = 2,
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

static const uint8_t decoder_lut[256] = {
    /* 0x00 - 0x0f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, CHAR_TYPE_WHITESPACE, CHAR_TYPE_WHITESPACE, 0, 0, CHAR_TYPE_WHITESPACE, 0, 0,
    /* 0x10 - 0x1f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x20 - 0x2f */ CHAR_TYPE_WHITESPACE, 0, CHAR_TYPE_QUOTE, 0, 0, 0, 0, 0, 0, 0, 0, 0, CHAR_TYPE_COMMA, CHAR_TYPE_MINUS, CHAR_TYPE_DECIMAL, 0,
    /* 0x30 - 0x3f */ 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, CHAR_TYPE_COLON, 0, 0, 0, 0, 0,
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
                        return -1;
                    }
                    case ESCAPE_CHAR_UNICODE: {
                        uint16_t code = 0;
                        if (_parse_hex4(state, &code) != 0) {
                            return -1;
                        }

                        uint32_t cp = (uint32_t)(code);

                        if (code >= 0xd800u && code <= 0xdbffu) {
                            if ((size_t)(state->end - state->current) < 2 ||
                                *state->current != '\\' || *(state->current + 1) != 'u') {
                                return -1;
                            }
                            state->current += 2;

                            uint16_t low = 0;
                            if (_parse_hex4(state, &low) != 0) {
                                return -1;
                            }

                            if (low < 0xdc00u || low > 0xdfffu) {
                                return -1;
                            }

                            cp = 0x10000u + (((uint32_t)(code - 0xd800u) << 10) | (uint32_t)(low - 0xdc00u));
                        } else if (code >= 0xdc00u && code <= 0xdfffu) {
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
            case STR_CHAR_TYPE_INVALID: {
                // fallthrough
            }
            default: {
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
    if ((c = decoder_lut[(uint8_t)(ch)]) == CHAR_TYPE_NUMERIC) ull = (uint64_t)(ch - 0x30) + ull * 10; \
    else goto numeric_end;

    REPEAT_17(PARSE_NUMERIC)

#undef PARSE_NUMERIC

    ch = *(++state->current);
    if ((c = decoder_lut[(uint8_t)(ch)]) == CHAR_TYPE_NUMERIC) {
        const uint64_t n = (uint64_t)(ch - 0x30);
        if ((ull >= (INT64_MAX / 10)) && (ull != (INT64_MAX / 10) || n > ((INT64_MAX % 10) + sign))) {
            goto decode_real;
        }

        ull = n + ull * 10;

        if (decoder_lut[(uint8_t)(*(++state->current))] == CHAR_TYPE_NUMERIC) {
            goto decode_real;
        }
    }

numeric_end:
    if (c == CHAR_TYPE_DECIMAL) {
decode_real:
        errno = 0;
        const double d = strtod(sign ? start - 1 : start, (char **)(&state->current));
        if (errno == ERANGE) {
            return -1;
        }

        return orange_blob_put_f64(state->blob, d) == NULL;
    }

    if (ull > INT32_MAX + sign) {
        const int64_t ll = (int64_t)(sign ? ~ull + 1 : ull);
        return orange_blob_put_i64(state->blob, ll) == NULL;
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
            if (decoder_lut[(uint8_t)(*(++state->current))] != CHAR_TYPE_NUMERIC) {
                return -1;
            }

            if (_decode_numeric(state, 1) != 0) {
                return -1;
            }

            break;
        }
        case CHAR_TYPE_NUMERIC: {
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
                state->depth++;
                if (state->depth >= ORANGE_JSON_DECODE_DEPTH_LIMIT) {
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
                    return -1;
                }
                state->current++;

                for (c = decoder_lut[(uint8_t)(*state->current)]; c == CHAR_TYPE_WHITESPACE;) {
                    state->current++;
                    c = decoder_lut[(uint8_t)(*state->current)];
                }

                state->depth++;
                if (state->depth >= ORANGE_JSON_DECODE_DEPTH_LIMIT) {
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
                return -1;
            }

            if (*(state->current++) != 'u') {
                return -1;
            }

            if (*(state->current++) != 'e') {
                return -1;
            }

            if (orange_blob_put_bool(state->blob, true) == NULL) {
                return -1;
            }

            break;
        }
        case CHAR_TYPE_F: {
            state->current++;

            if (*(state->current++) != 'a') {
                return -1;
            }

            if (*(state->current++) != 'l') {
                return -1;
            }

            if (*(state->current++) != 's') {
                return -1;
            }

            if (*(state->current++) != 'e') {
                return -1;
            }

            if (orange_blob_put_bool(state->blob, false) == NULL) {
                return -1;
            }

            break;
        }
        case CHAR_TYPE_N: {
            state->current++;

            if (*(state->current++) != 'u') {
                return -1;
            }

            if (*(state->current++) != 'l') {
                return -1;
            }

            if (*(state->current++) != 'l') {
                return -1;
            }

            if (orange_blob_put_null(state->blob) == NULL) {
                return -1;
            }

            break;
        }
        case CHAR_TYPE_INVALID: {
            // fallthrough
        }
        default: {
            return -1;
        }
    }

    return 0;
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

    if (_decode(&state) != 0) {
        sha256_explicit_bzero(state.buffer, json_len);
        free(state.buffer);
        return -1;
    }

    sha256_explicit_bzero(state.buffer, json_len);
    free(state.buffer);

    for (uint8_t c = decoder_lut[(uint8_t)(*state.current)]; c == CHAR_TYPE_WHITESPACE;) {
        state.current++;
        c = decoder_lut[(uint8_t)(*state.current)];
    }

    if (state.current != state.end || *state.current != '\0') {
        return -1;
    }

    return 0;
}
