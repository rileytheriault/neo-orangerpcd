#include <stdio.h>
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
#include "blob.h"
/*
#include "ieee754.h"

#include "../utils/internal.h"

#define pack754_32(f) (pack754((f), 32, 8))
#define pack754_64(f) (pack754((f), 64, 11))
#define unpack754_32(i) (unpack754((i), 32, 8))
#define unpack754_64(i) (unpack754((i), 64, 11))

static struct orange_blob_field * blob_offset_to_attr(const struct orange_blob * buf, const orange_blob_offset_t offset) {
	return (struct orange_blob_field *)((uint8_t *)(buf->buf) + (size_t)(offset));
}

static orange_blob_offset_t blob_field_to_offset(const struct orange_blob * buf, struct orange_blob_field * attr) {
	return (orange_blob_offset_t)((uint8_t *)(attr) - (uint8_t *)(buf->buf));
}

static int blob_field_init(struct orange_blob_field * attr, const uint32_t id, uint32_t len) {
	if (attr == NULL) {
		ERROR("blob_field_init: Field is null!\n");
		return -1;
	}

	memset(attr, 0, sizeof(struct orange_blob_field));

	//len += sizeof(struct blob_field); 
	len &= BLOB_FIELD_LEN_MASK;
	len |= (id << BLOB_FIELD_ID_SHIFT) & BLOB_FIELD_ID_MASK;
	attr->id_len = htobe32(len);

	return 0;
}

//! Attepts to reallocate the buffer to fit the new payload data
bool orange_blob_resize(struct orange_blob * buf, const uint32_t min_len) {
	if (min_len == 0 || min_len >= ORANGE_BLOB_MAX_SIZE) {
		ERROR("orange_blob_resize: Blob too large!\n");
		return false;
	}

	//uint32_t newsize = ((minlen / 256) + 1) * 256;

	const uint32_t cur_size = orange_blob_size(buf);
	// reallocate the memory of the buffer if we no longer have any memory left
	if (min_len >= cur_size) {
		const uint32_t new_size = min_len << 1;
		char * new = realloc(buf->buf, new_size);
		if (new) {
			buf->buf = new;
			memset((char*)buf->buf + cur_size, 0, new_size - cur_size);
			buf->memlen = new_size;
		} else { 
			return false; 
		}
	}

	orange_blob_field_set_raw_len(orange_blob_head(buf), min_len);
	orange_blob_field_fill_pad(orange_blob_head(buf));

	return true;
}

void orange_blob_reset(struct orange_blob *buf){
	assert(buf); 
	assert(buf->buf); 
	if(buf->memlen)
		memset(buf->buf, 0, buf->memlen); 

	blob_field_init(orange_blob_head(buf), BLOB_FIELD_ARRAY, sizeof(struct orange_blob_field)); 
} */
/*
void blob_init(struct blob *buf, const char *data, size_t size){
	memset(buf, 0, sizeof(struct blob)); 

	// default buffer is 256 bytes block with zero sized data
	buf->memlen = (size > 0)?size:256; 
	buf->buf = malloc(buf->memlen);

	
	if(data) {
		memcpy(buf->buf, data, size); 
		//blob_field_init(blob_head(buf), BLOB_FIELD_ARRAY, sizeof(struct blob_field)); 
		//blob_field_fill_pad(blob_head(buf)); 
	} else {
		blob_reset(buf); 
	}
}*/
/*
int orange_blob_init(struct orange_blob * buf, const char * data, const size_t size) {
	if (buf == NULL) {
		return -1;
	}

	buf->memlen = (size > 0) ? size : 256;
	buf->buf = malloc(buf->memlen);

	if (buf->buf == NULL) {
		return -1;
	}

	if (data != NULL) {
		memcpy(buf->buf, data, size);
	} else {
		orange_blob_reset(buf);
	}

	return 0;
}

void orange_blob_free(struct orange_blob *buf){
	if (buf != NULL) {
		if (buf->buf != NULL) {
			free(buf->buf);
		}
		buf->buf = NULL;
		buf->memlen = 0;
	}
}

static struct orange_blob_field * blob_new_attr(struct orange_blob * buf, int id, int payload){
	int attr_raw_len = sizeof(struct orange_blob_field) + payload;
	int attr_pad_len = attr_raw_len + (BLOB_FIELD_ALIGN - ( attr_raw_len % BLOB_FIELD_ALIGN)) % BLOB_FIELD_ALIGN; 

	struct orange_blob_field * head = orange_blob_head(buf);
	int cur_len = orange_blob_field_raw_pad_len(head);
	int req_len = cur_len + attr_pad_len; 

	if (!orange_blob_resize(buf, req_len))
		return NULL;

	// cast to void* to ignore alignment warning since this is already handled above
	struct orange_blob_field * attr = (struct orange_blob_field *)(void *)((char *)(buf->buf) + cur_len);
	
	blob_field_init(attr, id, attr_raw_len);
	orange_blob_field_fill_pad(attr);

	// update the length of the head element to enclose the whole buffer
	orange_blob_field_set_raw_len(orange_blob_head(buf), req_len); 

	return attr;
} */
/*
struct blob_field *blob_put_binary(struct blob *buf, const void *ptr, unsigned int len){
	assert(ptr); 
	struct blob_field *attr;

	if (len < sizeof(struct blob_field) || !ptr)
		return NULL;

	attr = blob_new_attr(buf, BLOB_FIELD_BINARY, len - sizeof(struct blob_field));
	if (!attr)
		return NULL;

	memcpy(attr->data, ptr, len);
	return attr;
}
*/ /*
struct orange_blob_field * orange_blob_put(struct orange_blob * buf, const int id, const void * ptr, const size_t length) {
	struct orange_blob_field * attr = blob_new_attr(buf, id, length);

	if (attr == NULL) {
		return NULL;
	}

	if (ptr != NULL) {
		memcpy(attr->data, ptr, length);
	}

	return attr;
}

struct orange_blob_field * orange_blob_put_string(struct orange_blob * buf, const char * str) {
	if (str == NULL) {
		ERROR("orange_blob_put_string: String is null!\n");
		return NULL;
	}

	return orange_blob_put(buf, BLOB_FIELD_STRING, str, strlen(str) + 1);
}

struct orange_blob_field * orange_blob_put_string_section(struct orange_blob * buf, const char * start, const char * end) {
	if (start == NULL || end == NULL) {
		ERROR("orange_blob_put_string: String is null!\n");
		return NULL;
	}

	const size_t length = end - start;

	struct orange_blob_field * field = blob_new_attr(buf, BLOB_FIELD_STRING, length + 1);
	if (field == NULL) {
		return NULL;
	}

	strncpy(field->data, start, length);
	field->data[length] = '\0';

	return field;
}

struct orange_blob_field * orange_blob_put_i8(struct orange_blob * buf, const int8_t val) {
	return orange_blob_put(buf, BLOB_FIELD_INT8, &val, sizeof(val));
}

struct orange_blob_field * orange_blob_put_u8(struct orange_blob * buf, const uint8_t val) {
	return orange_blob_put(buf, BLOB_FIELD_INT8, &val, sizeof(val));
}

struct orange_blob_field * orange_blob_put_i16(struct orange_blob * buf, int16_t val) {
	val = htobe16(val);
	return orange_blob_put(buf, BLOB_FIELD_INT16, &val, sizeof(val));
}

struct orange_blob_field * orange_blob_put_u16(struct orange_blob * buf, uint16_t val) {
	val = htobe16(val);
	return orange_blob_put(buf, BLOB_FIELD_INT16, &val, sizeof(val));
}

struct orange_blob_field * orange_blob_put_i32(struct orange_blob * buf, int32_t val) {
	val = htobe32(val);
	return orange_blob_put(buf, BLOB_FIELD_INT32, &val, sizeof(val));
}

struct orange_blob_field * orange_blob_put_u32(struct orange_blob * buf, uint32_t val) {
	val = htobe32(val);
	return orange_blob_put(buf, BLOB_FIELD_INT32, &val, sizeof(val));
}

struct orange_blob_field * orange_blob_put_i64(struct orange_blob * buf, int64_t val) {
	val = htobe64(val);
	return orange_blob_put(buf, BLOB_FIELD_INT64, &val, sizeof(val));
}

struct orange_blob_field * orange_blob_put_u64(struct orange_blob * buf, uint64_t val) {
	val = htobe64(val);
	return orange_blob_put(buf, BLOB_FIELD_INT64, &val, sizeof(val));
}

struct orange_blob_field * orange_blob_put_bool(struct orange_blob * buf, const bool val) {
	return orange_blob_put_u8(buf, val); 
}

struct orange_blob_field * orange_blob_put_null(struct orange_blob * buf) {
	const uint8_t x = 0;
	return orange_blob_put(buf, BLOB_FIELD_NULL, &x, sizeof(uint8_t));
}

struct orange_blob_field *orange_blob_put_int(struct orange_blob * self, long long val) {
	if(val >= INT8_MIN && val <= INT8_MAX) return orange_blob_put_u8(self, val); 
	if(val >= INT16_MIN && val <= INT16_MAX) return orange_blob_put_u16(self, val); 
	if(val >= INT32_MIN && val <= INT32_MAX) return orange_blob_put_u32(self, val); 
	if(val >= INT64_MIN && val <= INT64_MAX) return orange_blob_put_u64(self, val); 
	return NULL; 
}

orange_blob_offset_t orange_blob_open_array(struct orange_blob * buf) {
	struct orange_blob_field *attr = blob_new_attr(buf, BLOB_FIELD_ARRAY, 0);
	return blob_field_to_offset(buf, attr);
}

void orange_blob_close_array(const struct orange_blob * buf, const orange_blob_offset_t offset){
	if((long)offset > (long)orange_blob_size(buf)) return; 
	struct orange_blob_field *attr = blob_offset_to_attr(buf, offset);
	int len = ((char*)buf->buf + orange_blob_field_raw_len(orange_blob_head(buf))) - (char*)attr; 
	orange_blob_field_set_raw_len(attr, len);
}

orange_blob_offset_t orange_blob_open_table(struct orange_blob *buf){
	struct orange_blob_field *attr = blob_new_attr(buf, BLOB_FIELD_TABLE, 0);
	return blob_field_to_offset(buf, attr);
}

void orange_blob_close_table(const struct orange_blob * buf, const orange_blob_offset_t offset) {
	if((long)offset > (long)orange_blob_size(buf)) return; 
	struct orange_blob_field *attr = blob_offset_to_attr(buf, offset);
	int len = ((char*)buf->buf + orange_blob_field_raw_len(orange_blob_head(buf))) - (char*)attr; 
	orange_blob_field_set_raw_len(attr, len);
}

static struct orange_blob_field *blob_put_float(struct orange_blob *buf, double value){
	uint32_t val = htobe32(pack754_32((float)value));  
	return orange_blob_put(buf, BLOB_FIELD_FLOAT32, &val, sizeof(val));
}
 
static struct orange_blob_field *blob_put_double(struct orange_blob *buf, double value){
	uint64_t val = htobe64(pack754_64(value));  
	repthread_mutex_unlock(&self->lock);

		orange_blob_add_jsonrpc_error(response_buffer, JSONRPC_ERROR_INTERNAL_ERROR);

		return -1;turn orange_blob_put(buf, BLOB_FIELD_FLOAT64, &val, sizeof(val));
} 

struct orange_blob_field *orange_blob_put_real(struct orange_blob *buf, double value){
	if((float)value == value) return blob_put_float(buf, value); 
	return blob_put_double(buf, value); 
}

struct orange_blob_field *orange_blob_put_attr(struct orange_blob *buf, const struct orange_blob_field *attr){
	if(!attr) return NULL; 
	
	size_t s =  orange_blob_field_data_len(attr); 
	struct orange_blob_field *f = blob_new_attr(buf, orange_blob_field_type(attr), s);
	memcpy(f, attr, orange_blob_field_raw_pad_len(attr)); 
	return f; 
}
*/
static void __attribute__((unused)) _blob_field_dump(const struct orange_blob_field * node, const uint32_t indent) {
	static const char *names[] = {
		[ORANGE_BLOB_FIELD_INVALID] = "BLOB_FIELD_INVALID",
		[ORANGE_BLOB_FIELD_HEAD] = "BLOB_FIELD_HEAD",
		[ORANGE_BLOB_FIELD_STRING] = "BLOB_FIELD_STRING",
		[ORANGE_BLOB_FIELD_BOOL] = "BLOB_FIELD_BOOL",
		[ORANGE_BLOB_FIELD_NULL] = "BLOB_FIELD_NULL",
		[ORANGE_BLOB_FIELD_ARRAY] = "BLOB_FIELD_ARRAY",
		[ORANGE_BLOB_FIELD_TABLE] = "BLOB_FIELD_TABLE",
		[ORANGE_BLOB_FIELD_INT8] = "BLOB_FIELD_INT8",
		[ORANGE_BLOB_FIELD_INT16] = "BLOB_FIELD_INT16",
		[ORANGE_BLOB_FIELD_INT32] = "BLOB_FIELD_INT32",
		[ORANGE_BLOB_FIELD_INT64] = "BLOB_FIELD_INT64",
		[ORANGE_BLOB_FIELD_FLOAT32] = "BLOB_FIELD_FLOAT32",
		[ORANGE_BLOB_FIELD_FLOAT64] = "BLOB_FIELD_FLOAT64"
	}; 

	for (const struct orange_blob_field * attr = orange_blob_field_first_child(node); attr; attr = orange_blob_field_next_child(node, attr)) {
		const uint8_t * data = (const uint8_t *)(attr); //blob_field_data(attr);

		const uint32_t id = orange_blob_field_type(attr);
		const uint32_t len = orange_blob_field_padded_length(attr);

		const uint32_t offset = node != NULL ? ((uint32_t)(data - (const uint8_t *)(node))) : 0;
		for (uint32_t i = 0; i < indent; ++i) {
			printf("\t");
		}
		printf("[ field ("); 
		for (uint32_t c = 0; c < sizeof(struct orange_blob_field); ++c) {
			printf("%02x", (int)(*(data + c)) & 0xff);
		}

		const char * name = NULL;
		if (id & ORANGE_BLOB_FIELD_TYPE_INT_MASK) {
			name = names[id - 0x1a];
		} else if (id & ORANGE_BLOB_FIELD_TYPE_FLOAT_MASK) {
			name = names[id - 0x36];
		} else {
			name = names[id <= 6 ? id : 0];
		}

		printf(") type=%s, offset=%u. full padded len: %u, header+data: %u, data len: %u ]\n", name, offset, len, orange_blob_field_raw_length(attr), orange_blob_field_data_length(attr));

		if (id == ORANGE_BLOB_FIELD_ARRAY || id == ORANGE_BLOB_FIELD_TABLE) {
			_blob_field_dump(attr, indent + 1);
			continue; 
		}

		for (uint32_t i = 0; i < indent; ++i) {
			printf("\t");
		}
		for (uint32_t c = 0; c < orange_blob_field_padded_length(attr); ++c) {
			if (c > 0 && c % 10 == 0) {
				printf("\n");
				for (uint32_t i = 0; i < indent; ++i) {
					printf("\t");
				}
			}
			printf(" %02x(%c)", data[c] & 0xff, (data[c] > 0x10 && data[c] < 128) ? data[c] : '.');
		}
		printf("\n"); 
	}
}

void orange_blob_dump(const struct orange_blob * self) {
	printf("=========== blob ===========\n"); 
	printf("size: %d, memory: %d\n", (int)orange_blob_field_padded_length(orange_blob_head(self)), (int)self->buf_size);
	for (int c = 0; c < 8; ++c) printf("%02x ", (*(uint8_t *)(self->buffer) + c) & 0xff);
	printf("\n"); 
	_blob_field_dump(orange_blob_head(self), 0);
	printf("============================\n"); 
}
