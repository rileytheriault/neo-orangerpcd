//
// Created by Riley J. Theriault (she/her) on 11/18/26.
// Email: rileyjtheriault@gmail.com
//

#include "blob_json_dec_fast.h"

#include <stdlib.h>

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
    CHAR_TYPE_PERIOD = 2,
    CHAR_TYPE_MINUS = 3,
    CHAR_TYPE_E = 4,
    CHAR_TYPE_QUOTE = 5,
    CHAR_TYPE_LBRACKET = 6,
    CHAR_TYPE_RBRACKET = 7,
    CHAR_TYPE_COMMA = 8,
    CHAR_TYPE_LBRACE = 9,
    CHAR_TYPE_RBRACE = 10,
    CHAR_TYPE_COLON = 11,
    CHAR_TYPE_T = 12,
    CHAR_TYPE_F = 13,
    CHAR_TYPE_N = 14,
    CHAR_TYPE_WHITESPACE = 15
};

static const uint8_t decoder_lut[256] = {
    /* 0x00 - 0x0f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, CHAR_TYPE_WHITESPACE, CHAR_TYPE_WHITESPACE, 0, 0, CHAR_TYPE_WHITESPACE, 0, 0,
    /* 0x10 - 0x1f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x20 - 0x2f */ CHAR_TYPE_WHITESPACE, 0, CHAR_TYPE_QUOTE, 0, 0, 0, 0, 0, 0, 0, 0, 0, CHAR_TYPE_COMMA, CHAR_TYPE_MINUS, CHAR_TYPE_PERIOD, 0,
    /* 0x30 - 0x3f */ 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, CHAR_TYPE_COLON, 0, 0, 0, 0, 0,
    /* 0x40 - 0x4f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    /* 0x50 - 0x5f */ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, CHAR_TYPE_LBRACKET, 0, CHAR_TYPE_RBRACKET, 0, 0,
    /* 0x60 - 0x6f */ 0, 0, 0, 0, 0, CHAR_TYPE_E, CHAR_TYPE_F, 0, 0, 0, 0, 0, 0, 0, CHAR_TYPE_N, 0,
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

static int _decode_numeric(struct decode_state * state) {
    const char * cur = state->current;
    uint8_t c;

    for (c = decoder_lut[(uint8_t)(*cur)]; c == CHAR_TYPE_NUMERIC;) {
        cur++;
        c = decoder_lut[(uint8_t)(*cur)];
    }

    if (c == CHAR_TYPE_PERIOD || c == CHAR_TYPE_E) {
        const double d = strtod(state->current, (char **)(&state->current));
        return orange_blob_put_real(state->blob, d) == NULL;
    }

    const int64_t ll = strtoll(state->current, (char **)(&state->current), 10);
    if (ll < (int32_t)(0x80000000) || ll > (int32_t)(0x7fffffff)) {
        return orange_blob_put_i64(state->blob, ll) == NULL;
    }

    const int32_t i = (int32_t)(ll);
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
            if (decoder_lut[(uint8_t)(*(state->current + 1))] != CHAR_TYPE_NUMERIC) {
                return -1;
            }

            // fallthrough
        }
        case CHAR_TYPE_NUMERIC: {
            if (_decode_numeric(state) != 0) {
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

            while (true) {
                for (c = decoder_lut[(uint8_t)(*state->current)]; c == CHAR_TYPE_WHITESPACE;) {
                    state->current++;
                    c = decoder_lut[(uint8_t)(*state->current)];
                }

                if (c == CHAR_TYPE_RBRACKET) {
                    state->current++;
                    break;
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

                if (c == CHAR_TYPE_RBRACKET) {
                    state->current++;
                    break;
                }

                if (c != CHAR_TYPE_COMMA) {
                    return -1;
                }
                state->current++;
            }

            orange_blob_close_array(state->blob, array);
            break;
        }
        case CHAR_TYPE_LBRACE: {
            state->current++;

            const orange_blob_offset_t table = orange_blob_open_table(state->blob);
            if (table == ORANGE_BLOB_INVALID_OFFSET) {
                return -1;
            }

            while (true) {
                for (c = decoder_lut[(uint8_t)(*state->current)]; c == CHAR_TYPE_WHITESPACE;) {
                    state->current++;
                    c = decoder_lut[(uint8_t)(*state->current)];
                }

                if (c == CHAR_TYPE_RBRACE) {
                    state->current++;
                    break;
                }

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
                    break;
                }

                if (c != CHAR_TYPE_COMMA) {
                    return -1;
                }
                state->current++;
            }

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

int orange_blob_put_json_fast(struct orange_blob * blob, const char * json, const size_t json_len) {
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
        free(state.buffer);
        return -1;
    }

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
