/*
	Copyright (C) 2010 Felix Fietkau <nbd@openwrt.org>
 	Copyright (C) 2015 Martin Schröder <mkschreder.uk@gmail.com>

    MODIFIED BY: Riley J. Theriault (she/her) in 2026
	EMAIL: rileyjtheriault@gmail.com

    This program is free software: you can redistribute it and/or modify
    it under the terms of the GNU General Public License as published by
    the Free Software Foundation, either version 3 of the License, or
    (at your option) any later version.

    This program is distributed in the hope that it will be useful,
    but WITHOUT ANY WARRANTY; without even the implied warranty of
    MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
    GNU General Public License for more details.

    You should have received a copy of the GNU General Public License
    along with this program.  If not, see <http://www.gnu.org/licenses/>.
*/

#include <endian.h>
#include "blob.h"
#include "blob_field.h"

#include "../utils/internal.h"

static const int blob_type_minlen[BLOB_FIELD_LAST] = {
	[BLOB_FIELD_STRING] = 1,
	[BLOB_FIELD_INT8] = sizeof(uint8_t),
	[BLOB_FIELD_INT16] = sizeof(uint16_t),
	[BLOB_FIELD_INT32] = sizeof(uint32_t),
	[BLOB_FIELD_INT64] = sizeof(uint64_t),
};

/*const char *blob_field_name(struct blob_field *attr){
	if(!blob_field_has_name(attr)) return ""; 
	struct blob_name_hdr *hdr = (struct blob_name_hdr*)attr->data; 
	return (char*)hdr->name; 
}*/
void orange_blob_field_fill_pad(struct orange_blob_field *attr) {
	if(!attr) return; 
	char *buf = (char *) attr;
	int len = orange_blob_field_raw_pad_len(attr);
	int delta = len - orange_blob_field_raw_len(attr);

	if (delta > 0)
		memset(buf + len - delta, 0, delta);
}

void orange_blob_field_set_raw_len(struct orange_blob_field *attr, uint32_t len){
	if(!attr) return; 
	if(len < sizeof(struct orange_blob_field)) len = sizeof(struct orange_blob_field);
	len &= BLOB_FIELD_LEN_MASK;
	attr->id_len &= ~htobe32(BLOB_FIELD_LEN_MASK);
	attr->id_len |= htobe32(len);
}
/*
bool blob_field_check_type(const void *ptr, unsigned int len, int type){
	const char *data = ptr;

	if (type >= BLOB_FIELD_LAST)
		return false;

	if (type >= BLOB_FIELD_INT8 && type <= BLOB_FIELD_INT64) {
		if (len != blob_type_minlen[type])
			return false;
	} else {
		if (len < blob_type_minlen[type])
			return false;
	}

	if (type == BLOB_FIELD_STRING && data[len - 1] != 0)
		return false;

	return true;
}
*/

bool
orange_blob_field_equal(const struct orange_blob_field *a1, const struct orange_blob_field *a2){
	if((!a1 || !a2) && (a1 != a2)) return false; 
	if((!a1 || !a2) && (a1 == a2)) return true; 

	if (!a1 && !a2)
		return true;

	if (!a1 || !a2)
		return false;

	if (orange_blob_field_raw_pad_len(a1) != orange_blob_field_raw_pad_len(a2))
		return false;

	return !memcmp(a1, a2, orange_blob_field_raw_pad_len(a1));
}

//! returns the data of the attribute
const void *orange_blob_field_data(const struct orange_blob_field *attr){
	if(!attr) return NULL; 
	return (const void *) attr->data;
}

/*
struct blob_field *blob_field_copy(struct blob_field *attr){
	if(!attr) return NULL; 
	struct blob_field *ret;
	int size = blob_field_raw_pad_len(attr);

	ret = malloc(size);
	if (!ret)
		return NULL;

	memcpy(ret, attr, size);
	return ret;
}
*/

static uint8_t blob_field_get_u8(const struct orange_blob_field *attr){
	assert(attr); 
	return *((const uint8_t *) attr->data);
}
/*
void blob_field_set_u8(const struct blob_field *attr, uint8_t val){
	if(!attr) return; 
	*((uint8_t *) attr->data) = val;
}
*/
static uint16_t blob_field_get_u16(const struct orange_blob_field *attr){
	assert(attr);
	const uint16_t *tmp = (const uint16_t*)(const void*)attr->data;
	return be16toh(*tmp);
}
/*
void
blob_field_set_u16(const struct blob_field *attr, uint16_t val){
	if(!attr) return; 
	uint16_t *tmp = (uint16_t*)attr->data;
	*tmp = htobe16(val); 
}
*/
static uint32_t blob_field_get_u32(const struct orange_blob_field *attr){
	assert(attr); 
	const uint32_t *tmp = (const uint32_t*)(const void*)attr->data;
	return be32toh(*tmp);
}
/*
void
blob_field_set_u32(const struct blob_field *attr, uint32_t val){
	if(!attr) return; 
	uint32_t *tmp = (uint32_t*)attr->data;
	*tmp = htobe32(val); 
}
*/
static uint64_t blob_field_get_u64(const struct orange_blob_field *attr){
	assert(attr); 
	const uint32_t *ptr = (const uint32_t *) orange_blob_field_data(attr);
	uint64_t tmp = ((uint64_t) be32toh(ptr[0])) << 32;
	tmp |= be32toh(ptr[1]);
	return tmp;
}

int8_t orange_blob_field_get_i8(const struct orange_blob_field * attr) {
	assert(attr); 
	return blob_field_get_u8(attr);
}
/*
void
blob_field_set_i8(const struct blob_field *attr, int8_t val){
	if(!attr) return; 
	blob_field_set_u8(attr, val);
}
*/
int16_t orange_blob_field_get_i16(const struct orange_blob_field * attr) {
	assert(attr); 
	return blob_field_get_u16(attr);
}
/*
void
blob_field_set_i16(const struct blob_field *attr, int16_t val){
	if(!attr) return; 
	blob_field_set_u16(attr, val);
}
*/
int32_t orange_blob_field_get_i32(const struct orange_blob_field * attr) {
	assert(attr); 
	return blob_field_get_u32(attr);
}
/*
void
blob_field_set_i32(const struct blob_field *attr, int32_t val){
	if(!attr) return;
	blob_field_set_u32(attr, val);
}
*/
int64_t orange_blob_field_get_i64(const struct orange_blob_field * attr) {
	assert(attr); 
	return blob_field_get_u64(attr);
}

static float blob_field_get_f32(const struct orange_blob_field *attr){
	assert(attr); 
	return unpack754_32(blob_field_get_u32(attr)); 
}

static double blob_field_get_f64(const struct orange_blob_field *attr){
	assert(attr); 
	return unpack754_64(blob_field_get_u64(attr)); 
}


long long orange_blob_field_get_int(const struct orange_blob_field * self){
	assert(self);  
	int type = orange_blob_field_get_type(self);
	switch(type){
		case BLOB_FIELD_INT8: return orange_blob_field_get_i8(self); 
		case BLOB_FIELD_INT16: return orange_blob_field_get_i16(self); 
		case BLOB_FIELD_INT32: return orange_blob_field_get_i32(self); 
		case BLOB_FIELD_INT64: return orange_blob_field_get_i64(self); 
		case BLOB_FIELD_FLOAT32: return blob_field_get_f32(self); 
		case BLOB_FIELD_FLOAT64: return blob_field_get_f64(self); 
		case BLOB_FIELD_STRING: {
			long long val; 
			sscanf(self->data, "%lli", &val); 
			return val; 
		} 
	}
	return 0; 
}

double orange_blob_field_get_real(const struct orange_blob_field *self){
	assert(self); 
	int type = orange_blob_field_get_type(self);
	switch(type){
		case BLOB_FIELD_INT8: return orange_blob_field_get_i8(self); 
		case BLOB_FIELD_INT16: return orange_blob_field_get_i16(self); 
		case BLOB_FIELD_INT32: return orange_blob_field_get_i32(self); 
		case BLOB_FIELD_INT64: return orange_blob_field_get_i64(self); 
		case BLOB_FIELD_FLOAT32: return blob_field_get_f32(self); 
		case BLOB_FIELD_FLOAT64: return blob_field_get_f64(self); 
		case BLOB_FIELD_STRING: {
			double val; 
			sscanf(self->data, "%lf", &val); 
			return val; 
		} 
	}
	return 0; 
}

bool orange_blob_field_get_bool(const struct orange_blob_field *self){
	assert(self); 
	return !!orange_blob_field_get_int(self); 
}

const char *
orange_blob_field_get_string(const struct orange_blob_field *attr){
	if(!attr) return NULL; 
	return attr->data;
}

/*
size_t blob_field_get_raw(const struct blob_field *attr, uint8_t *data, size_t data_size){
	assert(attr); 
	size_t s = blob_field_size(attr); 
	if(data_size > s) data_size = s; 
	memcpy(data, attr->data, data_size); 
	return data_size; 
}
*/

//! returns the type of the attribute 
blob_field_type orange_blob_field_get_type(const struct orange_blob_field *attr){
	if(!attr) return BLOB_FIELD_INVALID; 
	int id = (be32toh(attr->id_len) & BLOB_FIELD_ID_MASK) >> BLOB_FIELD_ID_SHIFT;
	return id;
}

bool orange_blob_field_type_is_integer(const blob_field_type type) {
	switch (type) {
		case BLOB_FIELD_INT8: return true;
		case BLOB_FIELD_INT16: return true;
		case BLOB_FIELD_INT32: return true;
		case BLOB_FIELD_INT64: return true;
		default: return false;
	}
}

static bool _blob_field_integer_type_matches(const blob_field_type type, const blob_field_type policy_type) {
	if (!orange_blob_field_type_is_integer(type) || !orange_blob_field_type_is_integer(policy_type)) {
		return false;
	}

	if (type <= policy_type) {
		return true;
	}

	return false;
}

/*
void blob_field_set_type(struct blob_field *self, int type){
	assert(self); 
	int id_len = be32toh(self->id_len); 
	id_len = (id_len & ~BLOB_FIELD_ID_MASK) | (type << BLOB_FIELD_ID_SHIFT); 	
	self->id_len = htobe32(id_len);
}
*/
//! returns full length of attribute
unsigned int
orange_blob_field_raw_len(const struct orange_blob_field *attr){
	assert(attr); 
	return (be32toh(attr->id_len) & BLOB_FIELD_LEN_MASK); 
}

//! includes length of data of the attribute
unsigned int
orange_blob_field_data_len(const struct orange_blob_field *attr){
	assert(attr); 
	return orange_blob_field_raw_len(attr) - sizeof(struct orange_blob_field);
}

//! returns padded length of full attribute
uint32_t 
orange_blob_field_raw_pad_len(const struct orange_blob_field *attr){
	assert(attr); 
	uint32_t len = orange_blob_field_raw_len(attr);
	len = (len + BLOB_FIELD_ALIGN - 1) & ~(BLOB_FIELD_ALIGN - 1);
	return len;
}

const struct orange_blob_field *orange_blob_field_first_child(const struct orange_blob_field *self){
	if(!self) return NULL; 
	if(orange_blob_field_raw_len(self) <= sizeof(struct orange_blob_field)) return NULL; 
	return (const struct orange_blob_field*)orange_blob_field_data(self); 
}

const struct orange_blob_field *orange_blob_field_next_child(const struct orange_blob_field *self, const struct orange_blob_field *child){
	if(!child) return NULL;
	// cast to void* to supress alignment warning since blob boundaries are always aligned 	
	const struct orange_blob_field *ret = (const struct orange_blob_field *)(const void*)((const char *) child + orange_blob_field_raw_pad_len(child));
	// check if we are still within bounds
	size_t offset = (const char*)ret - (const char*)self; 
	if(offset >= orange_blob_field_raw_pad_len(self)) return NULL; 
	return ret; 
}
static bool _blob_field_validate(const struct orange_blob_field *attr, const char *signature, const char **nk){
	const char *k = signature; 
	//printf("validating %s\n", signature); 
	const struct orange_blob_field *field = orange_blob_field_first_child(attr); 
	if(!field) return false; // correctly handle empty message!
	while(*k && field){
		//printf("KEY: %c\n", *k); 
		switch(*k){
			case '{': 
				if(orange_blob_field_get_type(field) != BLOB_FIELD_TABLE) return false;
				if(!_blob_field_validate(field, k + 1, &k)) return false; 
				//printf("continuing at %s\n", k); 
				break; 
			case '}': 
				//printf("closing\n"); 
				if(!field) {
					printf("exiting level\n"); 
					if(nk) *nk = k ; 
					return true; 
				}
				k = signature; 
				continue; 
				break; 
			case '[': 
				//printf("parsing array!\n"); 
				if(orange_blob_field_get_type(field) != BLOB_FIELD_ARRAY) return false;
				if(!_blob_field_validate(field, k + 1, &k)) return false; 
				break;
			case ']': 
				//printf("closing array\n"); 
				if(!field) return true; 
				k = signature; 
				continue; 
				break; 
			case 'i': 
				switch(orange_blob_field_get_type(field)){
					case BLOB_FIELD_INT8: 
					case BLOB_FIELD_INT16: 
					case BLOB_FIELD_INT32: 
					case BLOB_FIELD_INT64: 
						break; 
					default: 
						return false; 
				}
				break; 
			case 'f': 
				switch(orange_blob_field_get_type(field)){
					case BLOB_FIELD_FLOAT32: 
					case BLOB_FIELD_FLOAT64: 
						break; 
					default: 
						return false; 
				}
				break; 
			case 's': 
				if(orange_blob_field_get_type(field) != BLOB_FIELD_STRING) return false;
				break; 
			case 't': 
				if(orange_blob_field_get_type(field) != BLOB_FIELD_TABLE) return false;
				break; 
			case 'a': 
				if(orange_blob_field_get_type(field) != BLOB_FIELD_ARRAY) return false;
				break; 
			case 'v': 
				break; 
		}
		k++; 
		field = orange_blob_field_next_child(attr, field); 
		//printf("next field %s %d\n", k, blob_field_type(field)); 
	}
	//printf("exiting at %s\n", k); 
	if(nk) *nk = k; 
	return true; 
}

bool orange_blob_field_validate(const struct orange_blob_field *attr, const char *signature){
	if(!attr) return false; 
	return _blob_field_validate(attr, signature, NULL); 
}

bool orange_blob_field_parse(const struct orange_blob_field *attr, const char *signature, const struct orange_blob_field **out, int out_size){
	if(!attr) return false;  
	memset(out, 0, sizeof(struct orange_blob_field*) * out_size); 
	if(!orange_blob_field_validate(attr, signature)) return false; 
	for(const struct orange_blob_field *a = orange_blob_field_first_child(attr); a && out_size; a = orange_blob_field_next_child(attr, a)){
		*out = a; 
		out++; 
		out_size--; 
	}
	return true; 
}

int orange_blob_field_parse_table_values(const struct orange_blob_field * table, struct orange_blob_policy * policy, const size_t policy_size) {
	if (table == NULL || policy == NULL || policy_size == 0) {
		ERROR("blob_field_parse_table_values: Invalid param!\n");
		return -1;
	}

	if (orange_blob_field_get_type(table) != BLOB_FIELD_TABLE) {
		ERROR("blob_field_parse_table_values: Invalid param! Blob field is not a table!\n");
		return -1;
	}

	const struct orange_blob_field * key = NULL;
	const struct orange_blob_field * value = NULL;

	size_t policy_matches = 0;

	orange_blob_field_for_each_kv(table, key, value) {
		if (policy_matches >= policy_size) {
			break;
		}

		if (key == NULL || value == NULL) {
			ERROR("blob_field_parse_table_values: Field is null!\n");
			return -1;
		}

		const uint8_t key_type = orange_blob_field_get_type(key);
		const uint8_t value_type = orange_blob_field_get_type(value);

		if (key_type != BLOB_FIELD_STRING) {
			ERROR("blob_field_parse_table_values: Table key type is not a string!\n");
			return -1;
		}

		if (value_type == BLOB_FIELD_INVALID) {
			ERROR("blob_field_parse_table_values: Table value is invalid!\n");
			return -1;
		}

		const char * key_string = orange_blob_field_get_string(key);
		if (key_string == NULL || strlen(key_string) == 0) {
			return -1;
		}

		for (size_t policy_index = 0; policy_index < policy_size; ++policy_index) {
			if (policy[policy_index].name == NULL) {
				ERROR("blob_field_parse_table_values: Policy name is null!\n");
				return -1;
			}

			if (policy[policy_index].value != NULL) {
				continue;
			}

			if (strcmp(key_string, policy[policy_index].name) == 0) {
				if (value_type != policy[policy_index].type && policy[policy_index].type != BLOB_FIELD_ANY) {
					if (!_blob_field_integer_type_matches(value_type, policy[policy_index].type)) {
						ERROR("blob_field_parse_table_values: Table value type does not match policy!\n");
						return -1;
					}
				}

				policy[policy_index].value = value;

				policy_matches++;

				break;
			}
		}
	}

	if (policy_matches != policy_size) {
		ERROR("blob_field_parse_table_values: Only matched %zu values to policy with size of %zu!\n", policy_matches, policy_size);
		return -1;
	}

	return 0;
}

int orange_blob_field_parse_array_values(const struct orange_blob_field * array, struct orange_blob_policy * policy, const size_t policy_size, const bool match_all_required) {
	if (array == NULL || policy == NULL || policy_size == 0) {
		ERROR("blob_field_parse_array_values: Invalid param!\n");
		return -1;
	}

	if (orange_blob_field_get_type(array) != BLOB_FIELD_ARRAY) {
		ERROR("blob_field_parse_array_values: Invalid param! Blob field is not an array!\n");
		return -1;
	}

	const struct orange_blob_field * item = NULL;

	size_t policy_index = 0;

	orange_blob_field_for_each_child(array, item) {
		if (policy_index >= policy_size) {
			return -1;
		}

		if (item == NULL) {
			return -1;
		}

		const uint8_t item_type = orange_blob_field_get_type(item);
		if (item_type == BLOB_FIELD_INVALID) {
			return -1;
		}

		if (policy[policy_index].value != NULL) {
			ERROR("blob_field_parse_array_values: Policy value already set! Must be null!\n");
			return -1;
		}

		if (item_type != policy[policy_index].type && policy[policy_index].type != BLOB_FIELD_ANY) {
			return -1;
		}

		policy[policy_index].value = item;
		policy_index++;
	}

	if (policy_index != policy_size && match_all_required) {
		return -1;
	}

	return 0;
}

bool orange_blob_field_parse_values(const struct orange_blob_field *attr, struct orange_blob_policy *policy, int policy_size){
	if(!attr) return false; 
	bool valid = true; 
	if(orange_blob_field_get_type(attr) == BLOB_FIELD_TABLE){
		const struct orange_blob_field *key, *value; 
		int processed = 0; 
		orange_blob_field_for_each_kv(attr, key, value){
			if(processed == policy_size) return false; 
			for(int c = 0; c < policy_size; c++){
				if(strcmp(orange_blob_field_get_string(key), policy[c].name) == 0){
					if(policy[c].type == BLOB_FIELD_ANY || orange_blob_field_get_type(value) == policy[c].type) {
						policy[c].value = value; 
					} else { policy[c].value = NULL; valid = false; }
					processed++; 
					break; 
				}
			}
		}
	} else if(orange_blob_field_get_type(attr) == BLOB_FIELD_ARRAY){
		const struct orange_blob_field *child; 
		int pidx = 0; 
		orange_blob_field_for_each_child(attr, child){
			if(!policy_size) return false; 
			if(policy[pidx].type == BLOB_FIELD_ANY || orange_blob_field_get_type(child) == policy[pidx].type) {
				policy[pidx].value = child; 
			} else { policy[pidx].value = NULL; valid = false; }
			pidx++; 
			policy_size--; 
		}
	}
	return valid; 
}
