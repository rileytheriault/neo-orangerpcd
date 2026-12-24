//
// Created by Riley J. Theriault (she/her) on 11/18/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_BLOB_JSON_FAST_H
#define ORANGERPCD_BLOB_JSON_FAST_H

#include "orange_blob_field.h"

extern const char g_numeric_encoder_lut[200];

int orange_blob_field_to_json(const struct orange_blob_field * field, char ** out_json, size_t * out_length);
int orange_blob_field_to_formatted_json(const struct orange_blob_field * field, size_t indent, char ** out_json, size_t * out_length);

#endif //ORANGERPCD_BLOB_JSON_FAST_H
