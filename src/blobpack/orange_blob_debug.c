//
// Created by Riley J. Theriault (she/her) on 11/29/26.
// Email: rileyjtheriault@gmail.com
//

#include "blobpack/orange_blob_debug.h"

#include <stdio.h>

static void _blob_field_dump(const struct orange_blob_field * node, const uint32_t indent) {
	static const char * names[] = {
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
	
	const struct orange_blob_field * field = NULL;

	orange_blob_field_for_each_child(node, field) {
		const uint8_t * data = (const uint8_t *)(field);

		const uint32_t id = orange_blob_field_type(field);
		const uint32_t len = orange_blob_field_padded_length(field);

		const uint32_t offset = node != NULL ? ((uint32_t)(data - (const uint8_t *)(node))) : 0;
		for (uint32_t i = 0; i < indent; ++i) {
			printf("\t");
		}
		printf("[ field (");
		for (uint32_t c = 0; c < sizeof(struct orange_blob_field); ++c) {
			printf("%02x", (int)(*(data + c)) & 0xff);
		}

		printf(") type=%s, offset=%u. full padded len: %u, header+data: %u, data len: %u ]\n", names[id], offset, len, orange_blob_field_raw_length(field), orange_blob_field_data_length(field));

		if (id == ORANGE_BLOB_FIELD_ARRAY || id == ORANGE_BLOB_FIELD_TABLE) {
			_blob_field_dump(field, indent + 1);
			continue;
		}

		for (uint32_t i = 0; i < indent; ++i) {
			printf("\t");
		}
		for (uint32_t c = 0; c < orange_blob_field_padded_length(field); ++c) {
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
	for (int c = 0; c < 8; ++c) {
		printf("%02x ", (*(uint8_t *)(self->buffer) + c) & 0xff);
	}
	printf("\n");
	_blob_field_dump(orange_blob_head(self), 0);
	printf("============================\n");
}

void orange_blob_field_dump(const struct orange_blob_field * self) {
	_blob_field_dump(self, 0);
}
