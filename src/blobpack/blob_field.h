/*
	copyright (c) 2010 felix fietkau <nbd@openwrt.org>
 	copyright (c) 2015 martin schröder <mkschreder.uk@gmail.com>

    MODIFIED BY: Riley J. Theriault (she/her) in 2026
	EMAIL: rileyjtheriault@gmail.com

    this program is free software: you can redistribute it and/or modify
    it under the terms of the gnu general public license as published by
    the free software foundation, either version 3 of the license, or
    (at your option) any later version.

    this program is distributed in the hope that it will be useful,
    but without any warranty; without even the implied warranty of
    merchantability or fitness for a particular purpose.  see the
    gnu general public license for more details.

    you should have received a copy of the gnu general public license
    along with this program.  if not, see <http://www.gnu.org/licenses/>.
*/

#pragma once

/*
#include <stdint.h>
#include "ieee754.h"

#define BLOB_FIELD_ID_MASK  0x7f000000
#define BLOB_FIELD_ID_SHIFT 24
#define BLOB_FIELD_LEN_MASK 0x00ffffff
#define BLOB_FIELD_ALIGN    4
#define BLOB_FIELD_HAS_NAME 0x80000000

typedef uint8_t orange_blob_field_type;

// a blob attribute header 
struct orange_blob_field {
	uint32_t id_len;
	char data[];
};

struct orange_blob_field_policy {
	const char *name;
	uint8_t type;
};

//! returns the data of the attribute
const void * orange_blob_field_data(const struct orange_blob_field * attr);

//! returns the type of the attribute 
orange_blob_field_type orange_blob_field_get_type(const struct orange_blob_field * attr);
bool orange_blob_field_type_is_integer(orange_blob_field_type type);

//! returns full length of attribute
uint32_t orange_blob_field_raw_len(const struct orange_blob_field * attr);
void orange_blob_field_set_raw_len(struct orange_blob_field * attr, uint32_t raw_len);

//! includes length of data of the attribute
uint32_t orange_blob_field_data_len(const struct orange_blob_field * attr);

//! returns padded length of full attribute
uint32_t orange_blob_field_raw_pad_len(const struct orange_blob_field * attr);

//! get current attribute as an integer

bool orange_blob_field_get_bool(const struct orange_blob_field * self);
int64_t orange_blob_field_get_int(const struct orange_blob_field * self);
double orange_blob_field_get_real(const struct orange_blob_field * self);
const char * orange_blob_field_get_string(const struct orange_blob_field * self);
//size_t blob_field_get_binary(const struct blob_field *attr, uint8_t *data, size_t data_size);


int8_t orange_blob_field_get_i8(const struct orange_blob_field * attr);
int16_t orange_blob_field_get_i16(const struct orange_blob_field * attr);
int32_t orange_blob_field_get_i32(const struct orange_blob_field * attr);
int64_t orange_blob_field_get_i64(const struct orange_blob_field * attr);
*/
/*
uint8_t blob_field_get_u8(const struct blob_field *attr); 
uint8_t blob_field_set_u8(const struct blob_field *attr, uint8_t val); 
uint16_t blob_field_get_u16(const struct blob_field *attr); 
void blob_field_set_u16(const struct blob_field *attr, uint16_t val); 
uint32_t blob_field_get_u32(const struct blob_field *attr); 
void blob_field_set_u32(const struct blob_field *attr, uint32_t val); 
uint64_t blob_field_get_u64(const struct blob_field *attr); 
int8_t blob_field_get_i8(const struct blob_field *attr); 
void blob_field_set_i8(const struct blob_field *attr, int8_t val); 
int16_t blob_field_get_i16(const struct blob_field *attr); 
void blob_field_set_i16(const struct blob_field *attr, int16_t val); 
int32_t blob_field_get_i32(const struct blob_field *attr); 
void blob_field_set_i32(const struct blob_field *attr, int32_t val); 
int64_t blob_field_get_i64(const struct blob_field *attr); 
const char *blob_field_get_string(const struct blob_field *attr); 
void blob_field_get_raw(const struct blob_field *attr, uint8_t *data, size_t data_size); 
float blob_field_get_float(const struct blob_field *attr); 
double blob_field_get_double(const struct blob_field *attr); 
*/
/*
void orange_blob_field_fill_pad(struct orange_blob_field * attr);
//extern void blob_field_set_raw_len(struct blob_field *attr, unsigned int len);
bool orange_blob_field_equal(const struct orange_blob_field * a1, const struct orange_blob_field * a2);
struct orange_blob_field * orange_blob_field_copy(struct orange_blob_field * attr);
//bool blob_field_check_type(const void *ptr, unsigned int len, int type);

const struct orange_blob_field * orange_blob_field_first_child(const struct orange_blob_field * self);
const struct orange_blob_field * orange_blob_field_next_child(const struct orange_blob_field * self, const struct orange_blob_field * child);

void orange_blob_field_dump(const struct orange_blob_field * self);

bool orange_blob_field_validate(const struct orange_blob_field * attr, const char * signature);

bool orange_blob_field_parse(const struct orange_blob_field * attr, const char * signature, const struct orange_blob_field ** out, int out_size);

struct orange_blob_policy;

int orange_blob_field_parse_table_values(const struct orange_blob_field * table, struct orange_blob_policy * policy, size_t policy_size);
int orange_blob_field_parse_array_values(const struct orange_blob_field * array, struct orange_blob_policy * policy, size_t policy_size, bool match_all_required);

bool orange_blob_field_parse_values(const struct orange_blob_field * field, struct orange_blob_policy * policy, int policy_size);

#define orange_blob_field_for_each_kv(attr, key, value) \
	for(key = orange_blob_field_first_child(attr), value = orange_blob_field_next_child(attr, key); \
		key && value; \
		key = orange_blob_field_next_child(attr, value), value = orange_blob_field_next_child(attr, key))

#define orange_blob_field_for_each_child(attr, child) \
	for(child = orange_blob_field_first_child(attr); child; child = orange_blob_field_next_child(attr, child))
*/