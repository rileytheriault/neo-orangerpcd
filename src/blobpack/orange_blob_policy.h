//
// Created by Riley J. Theriault (she/her) on 11/20/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_ORANGE_BLOB_POLICY_H
#define ORANGERPCD_ORANGE_BLOB_POLICY_H

#include "orange_blob_field.h"

struct orange_blob_policy {
    const char * name;
    uint8_t type;
    const struct orange_blob_field * value;
};

int orange_blob_field_parse_array_values(const struct orange_blob_field * array, struct orange_blob_policy * policy, size_t policy_size, bool match_all_required);
int orange_blob_field_parse_table_values(const struct orange_blob_field * table, struct orange_blob_policy * policy, size_t policy_size, bool match_all_required);

#endif //ORANGERPCD_ORANGE_BLOB_POLICY_H
