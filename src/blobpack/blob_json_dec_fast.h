//
// Created by Riley J. Theriault (she/her) on 11/18/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_BLOB_JSON_DEC_FAST_H
#define ORANGERPCD_BLOB_JSON_DEC_FAST_H

#include "orange_blob.h"

#define ORANGE_JSON_DECODE_DEPTH_LIMIT 10

// NOTE: JSON string is expected to be null terminated
int orange_blob_put_json_fast(struct orange_blob * blob, const char * json, size_t json_len);

#endif //ORANGERPCD_BLOB_JSON_DEC_FAST_H
