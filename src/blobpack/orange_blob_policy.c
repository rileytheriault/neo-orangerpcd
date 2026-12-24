//
// Created by Riley J. Theriault (she/her) on 11/20/26.
// Email: rileyjtheriault@gmail.com
//

#include "blobpack/orange_blob_policy.h"

#include <stdarg.h>
#include <stdlib.h>
#include <string.h>

#include "internal.h"
#include "crypto/sha256.h"
#include "rpc/orange_session.h"

struct orange_blob_policy_error {
	char * buffer;
	size_t buffer_size;
	char * offset;
};

static int _init_error_buffer(struct orange_blob_policy_error * err, const size_t buffer_size) {
	err->buffer_size = buffer_size > 512 ? buffer_size : 512;
	err->buffer = malloc(err->buffer_size);
	if (err->buffer == NULL) {
		ERROR("Failed to allocate buffer for err!\n");
		return -1;
	}
	sha256_explicit_bzero(err->buffer, buffer_size);
	err->offset = err->buffer;
	return 0;
}

static void _free_error_buffer(struct orange_blob_policy_error * err) {
    if (err == NULL) {
        return;
    }
    free(err->buffer);
    err->buffer = NULL;
    err->buffer_size = 0;
    err->offset = NULL;
}

static int _check_buffer(struct orange_blob_policy_error * err, const size_t n) {
    if (err->offset + n >= err->buffer + err->buffer_size) {
        const size_t new_size = (err->buffer_size + n) << 1;
        const size_t offset_idx = (size_t)(err->offset - err->buffer);
        char * new_buffer = realloc(err->buffer, new_size);
        if (new_buffer == NULL) {
            return -1;
        }
        err->buffer = new_buffer;
        err->buffer_size = new_size;
        err->offset = err->buffer + offset_idx;
    }
    return 0;
}

static int _put_buffer(struct orange_blob_policy_error * err, const char * fmt, ...) {
    va_list args;
    va_start(args, fmt);
    size_t remaining = (size_t)(err->buffer + err->buffer_size - err->offset);
    int snprintf_ret = vsnprintf(err->offset, remaining, fmt, args);
    va_end(args);

    if (snprintf_ret < 0) {
        return -1;
    }

    if (snprintf_ret >= err->buffer_size) {
        if (_check_buffer(err, snprintf_ret) != 0) {
            return -1;
        }
        remaining = (size_t)(err->buffer + err->buffer_size - err->offset);

        va_start(args, fmt);
        snprintf_ret = vsnprintf(err->offset, remaining, fmt, args);
        va_end(args);

        if (snprintf_ret < 0 || snprintf_ret >= err->buffer_size) {
            return -1;
        }
    }

    err->offset += snprintf_ret;
    return 0;
}

// ReSharper disable once CppParameterMayBeConst
static int _vput_buffer(struct orange_blob_policy_error * err, const char * fmt, va_list args) {
    size_t remaining = (size_t)(err->buffer + err->buffer_size - err->offset);
    int snprintf_ret = vsnprintf(err->offset, remaining, fmt, args);
    if (snprintf_ret < 0) {
        return -1;
    }

    if (snprintf_ret >= err->buffer_size) {
        if (_check_buffer(err, snprintf_ret) != 0) {
            return -1;
        }
        remaining = (size_t)(err->buffer + err->buffer_size - err->offset);
        snprintf_ret = vsnprintf(err->offset, remaining, fmt, args);
        if (snprintf_ret < 0 || snprintf_ret >= err->buffer_size) {
            return -1;
        }
    }

    err->offset += snprintf_ret;
    return 0;
}

static void _append_type_str(struct orange_blob_policy_error * err, const enum orange_blob_field_type_e type, const uint16_t flag) {
	switch (type) {
		case ORANGE_BLOB_FIELD_STRING: {
			const char str[] = "string";
			memcpy(err->offset, str, sizeof(str) - 1);
			err->offset += sizeof(str) - 1;
			break;
		}
		case ORANGE_BLOB_FIELD_BOOL: {
			const char str[] = "bool";
			memcpy(err->offset, str, sizeof(str) - 1);
			err->offset += sizeof(str) - 1;
			break;
		}
		case ORANGE_BLOB_FIELD_NULL: {
			const char str[] = "null";
			memcpy(err->offset, str, sizeof(str) - 1);
			err->offset += sizeof(str) - 1;
			break;
		}
		case ORANGE_BLOB_FIELD_ARRAY: {
			const char str[] = "array";
			memcpy(err->offset, str, sizeof(str) - 1);
			err->offset += sizeof(str) - 1;
			break;
		}
		case ORANGE_BLOB_FIELD_TABLE: {
			const char str[] = "table";
			memcpy(err->offset, str, sizeof(str) - 1);
			err->offset += sizeof(str) - 1;
			break;
		}
		case ORANGE_BLOB_FIELD_INT8: {
			if (flag) {
				const char str[] = "uint8";
				memcpy(err->offset, str, sizeof(str) - 1);
				err->offset += sizeof(str) - 1;
			} else {
				const char str[] = "int8";
				memcpy(err->offset, str, sizeof(str) - 1);
				err->offset += sizeof(str) - 1;
			}
			break;
		}
		case ORANGE_BLOB_FIELD_INT16: {
			if (flag) {
				const char str[] = "uint16";
				memcpy(err->offset, str, sizeof(str) - 1);
				err->offset += sizeof(str) - 1;
			} else {
				const char str[] = "int16";
				memcpy(err->offset, str, sizeof(str) - 1);
				err->offset += sizeof(str) - 1;
			}
			break;
		}
		case ORANGE_BLOB_FIELD_INT32: {
			if (flag) {
				const char str[] = "uint32";
				memcpy(err->offset, str, sizeof(str) - 1);
				err->offset += sizeof(str) - 1;
			} else {
				const char str[] = "int32";
				memcpy(err->offset, str, sizeof(str) - 1);
				err->offset += sizeof(str) - 1;
			}
			break;
		}
		case ORANGE_BLOB_FIELD_INT64: {
			if (flag) {
				const char str[] = "uint64";
				memcpy(err->offset, str, sizeof(str) - 1);
				err->offset += sizeof(str) - 1;
			} else {
				const char str[] = "int64";
				memcpy(err->offset, str, sizeof(str) - 1);
				err->offset += sizeof(str) - 1;
			}
			break;
		}
		case ORANGE_BLOB_FIELD_FLOAT32: {
			const char str[] = "float";
			memcpy(err->offset, str, sizeof(str) - 1);
			err->offset += sizeof(str) - 1;
		}
		case ORANGE_BLOB_FIELD_FLOAT64: {
			const char str[] = "double";
			memcpy(err->offset, str, sizeof(str) - 1);
			err->offset += sizeof(str) - 1;
		}
		case ORANGE_BLOB_FIELD_ANY: {
			const char str[] = "any";
			memcpy(err->offset, str, sizeof(str) - 1);
			err->offset += sizeof(str) - 1;
		}
		default: {
			const char str[] = "<unknown type>";
			memcpy(err->offset, str, sizeof(str) - 1);
			err->offset += sizeof(str) - 1;
			break;
		}
	}
}

static int _put_policy_signature(struct orange_blob_policy_error * err, const struct orange_blob_policy * policy,
								 const size_t policy_size, const bool table) {
	if (policy == NULL) {
		return 0;
	}
	size_t i = 0;
	for (; i < policy_size - 1; ++i) {
		if (policy[i].name != NULL) {
			const size_t name_len = strlen(policy[i].name);
			if (_check_buffer(err, 0x80 + name_len) != 0) {
				return -1;
			}
			if (table) {
				memcpy(err->offset, policy[i].name, name_len);
				err->offset += name_len;
				if (policy[i].flags & ORANGE_BLOB_POLICY_OPTIONAL) {
					const char str[] = "?: ";
					memcpy(err->offset, str, sizeof(str) - 1);
					err->offset += sizeof(str) - 1;
				} else {
					const char str[] = ": ";
					memcpy(err->offset, str, sizeof(str) - 1);
					err->offset += sizeof(str) - 1;
				}
				_append_type_str(err, policy[i].type, policy[i].flags & ORANGE_BLOB_POLICY_UNSIGNED);
				const char str[] = ", ";
				memcpy(err->offset, str, sizeof(str) - 1);
				err->offset += sizeof(str) - 1;
			} else {
				_append_type_str(err, policy[i].type, policy[i].flags & ORANGE_BLOB_POLICY_UNSIGNED);
				*(err->offset++) = ' ';
				memcpy(err->offset, policy[i].name, name_len);
				err->offset += name_len;
				if (policy[i].flags & ORANGE_BLOB_POLICY_OPTIONAL) {
					const char str[] = "?, ";
					memcpy(err->offset, str, sizeof(str) - 1);
					err->offset += sizeof(str) - 1;
				} else {
					const char str[] = ", ";
					memcpy(err->offset, str, sizeof(str) - 1);
					err->offset += sizeof(str) - 1;
				}
			}
		} else {
			if (_check_buffer(err, 0x80) != 0) {
				return -1;
			}
			_append_type_str(err, policy[i].type, policy[i].flags & ORANGE_BLOB_POLICY_UNSIGNED);
			if (policy[i].flags & ORANGE_BLOB_POLICY_OPTIONAL) {
				const char str[] = "?, ";
				memcpy(err->offset, str, sizeof(str) - 1);
				err->offset += sizeof(str) - 1;
			} else {
				const char str[] = ", ";
				memcpy(err->offset, str, sizeof(str) - 1);
				err->offset += sizeof(str) - 1;
			}
		}
	}
	if (i < policy_size) {
		if (policy[i].name != NULL) {
			const size_t name_len = strlen(policy[i].name);
			if (_check_buffer(err, 0x80 + name_len) != 0) {
				return -1;
			}
			if (table) {
				memcpy(err->offset, policy[i].name, name_len);
				err->offset += name_len;
				if (policy[i].flags & ORANGE_BLOB_POLICY_OPTIONAL) {
					const char str[] = "?: ";
					memcpy(err->offset, str, sizeof(str) - 1);
					err->offset += sizeof(str) - 1;
				} else {
					const char str[] = ": ";
					memcpy(err->offset, str, sizeof(str) - 1);
					err->offset += sizeof(str) - 1;
				}
				_append_type_str(err, policy[i].type, policy[i].flags & ORANGE_BLOB_POLICY_UNSIGNED);
			} else {
				_append_type_str(err, policy[i].type, policy[i].flags & ORANGE_BLOB_POLICY_UNSIGNED);
				*(err->offset++) = ' ';
				memcpy(err->offset, policy[i].name, name_len);
				err->offset += name_len;
				if (policy[i].flags & ORANGE_BLOB_POLICY_OPTIONAL) {
					*(err->offset++) = '?';
				}
			}
		} else {
			if (_check_buffer(err, 0x80) != 0) {
				return -1;
			}
			_append_type_str(err, policy[i].type, policy[i].flags & ORANGE_BLOB_POLICY_UNSIGNED);
			if (policy[i].flags & ORANGE_BLOB_POLICY_OPTIONAL) {
				*(err->offset++) = '?';
			}
		}
	}
	return 0;
}

static int _put_blob_array_signature(struct orange_blob_policy_error * err, const struct orange_blob_field * array) {
	size_t i = 0;
	const struct orange_blob_field * item = orange_blob_field_first_child(array);
	for (const struct orange_blob_field * next = orange_blob_field_next_child(array, item);
		next != NULL; item = next, next = orange_blob_field_next_child(array, item)) {
		if (i >= 20) {
			const char str[] = " [ ... Arguments after #20 truncated ... ] ";
			if (_check_buffer(err, sizeof(str)) != 0) {
				return -1;
			}
			memcpy(err->offset, str, sizeof(str) - 1);
			err->offset += sizeof(str) - 1;
		}
		if (_check_buffer(err, 0x80) != 0) {
			return -1;
		}
		uint8_t flag = 0x00;
		if (orange_blob_field_is_integer(item) &&
			(orange_blob_field_flag(item) || orange_blob_field_get_int(item) >= 0)) {
			flag = 0x01;
		}
		_append_type_str(err, orange_blob_field_type(item), flag);
		const char str[] = ", ";
		memcpy(err->offset, str, sizeof(str) - 1);
		err->offset += sizeof(str) - 1;
		i++;
	}
	if (item != NULL && i < 20) {
		if (_check_buffer(err, 0x80) != 0) {
			return -1;
		}
		uint8_t flag = 0x00;
		if (orange_blob_field_is_integer(item) &&
			(orange_blob_field_flag(item) || orange_blob_field_get_int(item) >= 0)) {
			flag = 0x01;
		}
		_append_type_str(err, orange_blob_field_type(item), flag);
	}
	return 0;
}

static int _invalid_array_args_error(const struct orange_blob_field * array, const struct orange_blob_policy * policy,
								     const size_t policy_size, struct orange_blob /* nullable */ * blob, const char * error, ...) {
	if (blob == NULL) {
		return 0;
	}
	struct orange_blob_policy_error err = { 0 };
	if (_init_error_buffer(&err, 0x200) != 0) {
		ERROR("Failed to allocate error buffer!\n");
		return -1;
	}
	{
		const char str[] = "Blob Policy Error: ";
		if (_check_buffer(&err, sizeof(str)) != 0) {
			goto fallback;
		}
		memcpy(err.offset, str, sizeof(str) - 1);
		err.offset += sizeof(str) - 1;
	}
	va_list va_list_args;
	va_start(va_list_args, error);
	if (_vput_buffer(&err, error, va_list_args) != 0) {
		va_end(va_list_args);
		goto fallback;
	}
	va_end(va_list_args);
	{
		const char str[] = "\n        Expected: [";
		if (_check_buffer(&err, sizeof(str)) != 0) {
			goto fallback;
		}
		memcpy(err.offset, str, sizeof(str) - 1);
		err.offset += sizeof(str) - 1;
	}
	if (_put_policy_signature(&err, policy, policy_size, false) != 0) {
		goto fallback;
	}
	{
		const char str[] = "]\n        Got: [";
		if (_check_buffer(&err, sizeof(str)) != 0) {
			goto fallback;
		}
		memcpy(err.offset, str, sizeof(str) - 1);
		err.offset += sizeof(str) - 1;
	}
	if (_put_blob_array_signature(&err, array) != 0) {
		goto fallback;
	}
	const char str[] = "]\n";
	if (_check_buffer(&err, sizeof(str)) != 0) {
		goto fallback;
	}
	memcpy(err.offset, str, sizeof(str));
	orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_CODE_INVALID_PARAMS, err.buffer);
	_free_error_buffer(&err);
	return 0;
fallback:
	_free_error_buffer(&err);
	orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
	return 0;
}

int orange_blob_field_parse_array_values(const struct orange_blob_field * array, struct orange_blob_policy * policy,
										 const size_t policy_size, struct orange_blob /* nullable */ * blob) {
	if (orange_blob_field_type(array) != ORANGE_BLOB_FIELD_ARRAY) {
		return -1;
	}

	if (policy == NULL) {
		if (orange_blob_field_first_child(array) == NULL) {
			return 0;
		}
		_invalid_array_args_error(array, policy, policy_size, blob,
			"Too many values in array! Expected 0.");
		return -1;
	}

	size_t policy_idx = 0;
	const struct orange_blob_field * item;
	orange_blob_field_for_each_child(array, item) {
		if (policy_idx >= policy_size) {
			_invalid_array_args_error(array, policy, policy_size, blob,
				"Too many values in array! Expected %zu.", policy_size);
			return -1;
		}

		const uint16_t flags = policy[policy_idx].flags;
		const uint8_t item_type = orange_blob_field_type(item);
		const uint8_t policy_type = policy[policy_idx].type;
		if (policy_type == ORANGE_BLOB_FIELD_ANY) {
			// fallthrough
		} else if (item_type & ORANGE_BLOB_FIELD_TYPE_INT_MASK) {
			const bool integer_match = (policy_type & ORANGE_BLOB_FIELD_TYPE_INT_MASK) &&
									   (item_type <= policy_type) &&
									   (!(flags & ORANGE_BLOB_POLICY_UNSIGNED) ||
										   (orange_blob_field_flag(item) || orange_blob_field_get_int(item) >= 0));
			if (!integer_match) {
				goto type_mismatch;
			}
		} else if (item_type != policy_type) {
			const bool float_match = (item_type & ORANGE_BLOB_FIELD_TYPE_FLOAT_MASK) &&
									 (policy_type & ORANGE_BLOB_FIELD_TYPE_FLOAT_MASK) &&
									 (item_type <= policy_type);
			if (!float_match) {
				goto type_mismatch;
			}
		}
		policy[policy_idx].value = item;
		policy_idx++;
		continue;
type_mismatch:
		_invalid_array_args_error(array, policy, policy_size, blob,
			"Type of array item at index #%zu does not match policy!", policy_idx);
		return -1;
	}

	while (policy_idx < policy_size) {
		if (policy[policy_idx].flags & ORANGE_BLOB_POLICY_REQUIRED) {
			_invalid_array_args_error(array, policy, policy_size, blob,
			"Required array item #zu missing.", policy_idx);
			return -1;
		}

		if (policy[policy_idx].flags & ORANGE_BLOB_POLICY_OPTIONAL) {
			policy[policy_idx].value = NULL;
			policy_idx++;
			continue;
		}

		_invalid_array_args_error(array, policy, policy_size, blob,
			"Invalid flags for policy item #%zu!\n", policy_idx);
		return -1;
	}

	return 0;
}

static int _put_blob_table_signature(struct orange_blob_policy_error * err, const struct orange_blob_field * table) {
	size_t i = 0;
	const struct orange_blob_field * key;
	const struct orange_blob_field * value;
	orange_blob_field_for_each_kv(table, key, value) {
		if (i >= 20) {
			const char str[] = " [ ... Arguments after #20 truncated ... ] ";
			if (_check_buffer(err, sizeof(str)) != 0) {
				return -1;
			}
			memcpy(err->offset, str, sizeof(str) - 1);
			err->offset += sizeof(str) - 1;
		}
		if (_check_buffer(err, 0x80) != 0) {
			return -1;
		}
		if (i > 0) {
			const char str[] = ", ";
			memcpy(err->offset, str, sizeof(str) - 1);
			err->offset += sizeof(str) - 1;
		}
		if (orange_blob_field_type(key) == ORANGE_BLOB_FIELD_STRING) {
			const char * k = orange_blob_field_get_string(key);
			const size_t key_len = strlen(k);
			if (key_len > 20) {
				memcpy(err->offset, k, 20);
				err->offset += 20;
				const char str[] = "...<truncated>...";
				memcpy(err->offset, str, sizeof(str) - 1);
				err->offset += sizeof(str) - 1;
			} else {
				memcpy(err->offset, k, key_len);
				err->offset += key_len;
			}
		} else {
			const char str[] = "<invalid>";
			memcpy(err->offset, str, sizeof(str) - 1);
			err->offset += sizeof(str) - 1;
		}
		const char str[] = ": ";
		memcpy(err->offset, str, sizeof(str) - 1);
		err->offset += sizeof(str) - 1;
		uint8_t flag = 0x00;
		if (orange_blob_field_is_integer(value) &&
			(orange_blob_field_flag(value) || orange_blob_field_get_int(value) >= 0)) {
			flag = 0x01;
		}
		_append_type_str(err, orange_blob_field_type(value), flag);
		i++;
	}
	return 0;
}

static int _invalid_table_args_error(const struct orange_blob_field * table, const struct orange_blob_policy * policy,
									 const size_t policy_size, struct orange_blob /* nullable */ * blob, const char * error, ...) {
	if (blob == NULL) {
		return 0;
	}
	struct orange_blob_policy_error err = { 0 };
	if (_init_error_buffer(&err, 0x200) != 0) {
		ERROR("Failed to allocate error buffer!\n");
		return -1;
	}
	{
		const char str[] = "Blob Policy Error: ";
		if (_check_buffer(&err, sizeof(str)) != 0) {
			goto fallback;
		}
		memcpy(err.offset, str, sizeof(str) - 1);
		err.offset += sizeof(str) - 1;
	}
	va_list va_list_args;
	va_start(va_list_args, error);
	if (_vput_buffer(&err, error, va_list_args) != 0) {
		va_end(va_list_args);
		goto fallback;
	}
	va_end(va_list_args);
	{
		const char str[] = "\n        Expected: { ";
		if (_check_buffer(&err, sizeof(str)) != 0) {
			goto fallback;
		}
		memcpy(err.offset, str, sizeof(str) - 1);
		err.offset += sizeof(str) - 1;
	}
	if (_put_policy_signature(&err, policy, policy_size, true) != 0) {
		goto fallback;
	}
	{
		const char str[] = " }\n        Got: { ";
		if (_check_buffer(&err, sizeof(str)) != 0) {
			goto fallback;
		}
		memcpy(err.offset, str, sizeof(str) - 1);
		err.offset += sizeof(str) - 1;
	}
	if (_put_blob_table_signature(&err, table) != 0) {
		goto fallback;
	}
	const char str[] = " }\n";
	if (_check_buffer(&err, sizeof(str)) != 0) {
		goto fallback;
	}
	memcpy(err.offset, str, sizeof(str));
	orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_CODE_INVALID_PARAMS, err.buffer);
	_free_error_buffer(&err);
	return 0;
fallback:
	_free_error_buffer(&err);
	orange_blob_add_jsonrpc_error(blob, JSONRPC_ERROR_INVALID_PARAMS);
	return 0;
}

int orange_blob_field_parse_table_values(const struct orange_blob_field * table, struct orange_blob_policy * policy,
										 const size_t policy_size, struct orange_blob /* nullable */ * blob) {
	if (orange_blob_field_type(table) != ORANGE_BLOB_FIELD_TABLE) {
		return -1;
	}

	if (policy == NULL) {
		if (orange_blob_field_first_child(table) == NULL) {
			return 0;
		}
		_invalid_table_args_error(table, policy, policy_size, blob,
			"Too many values in table! Expected 0.");
		return -1;
	}

	const struct orange_blob_field * key;
	const struct orange_blob_field * value;
	orange_blob_field_for_each_kv(table, key, value) {
		const uint8_t key_type = orange_blob_field_type(key);
		if (key_type != ORANGE_BLOB_FIELD_STRING) {
			_invalid_table_args_error(table, policy, policy_size, blob,
			"Table keys are expected to be strings!");
		}
		const char * k = orange_blob_field_get_string(key);

		for (size_t policy_idx = 0; policy_idx < policy_size; ++policy_idx) {
			if (strcmp(k, policy[policy_idx].name) != 0) {
				continue;
			}

			const uint16_t flags = policy[policy_idx].flags;
			if (flags & ORANGE_BLOB_POLICY_FOUND) {
				_invalid_table_args_error(table, policy, policy_size, blob,
				"Duplicate parameter key '%s'.", k);
				return -1;
			}

			const uint8_t value_type = orange_blob_field_type(value);
			const uint8_t policy_type = policy[policy_idx].type;
			if (policy_type == ORANGE_BLOB_FIELD_ANY) {
				// fallthrough
			} else if (value_type & ORANGE_BLOB_FIELD_TYPE_INT_MASK) {
				const bool integer_match = (policy_type & ORANGE_BLOB_FIELD_TYPE_INT_MASK) &&
										   (value_type <= policy_type) &&
										   (!(flags & ORANGE_BLOB_POLICY_UNSIGNED) ||
											   (orange_blob_field_flag(value) || orange_blob_field_get_int(value) >= 0));
				if (!integer_match) {
					goto type_mismatch;
				}
			} else if (value_type != policy_type) {
				const bool float_match = (value_type & ORANGE_BLOB_FIELD_TYPE_FLOAT_MASK) &&
										 (policy_type & ORANGE_BLOB_FIELD_TYPE_FLOAT_MASK) &&
										 (value_type <= policy_type);
				if (!float_match) {
					goto type_mismatch;
				}
			}
			policy[policy_idx].value = value;
			policy[policy_idx].flags |= ORANGE_BLOB_POLICY_FOUND;
			break;
type_mismatch:
			_invalid_table_args_error(table, policy, policy_size, blob,
					"Type of table item '%s' does not match expected type.", k);
			return -1;
		}
	}

	for (size_t policy_idx = 0; policy_idx < policy_size; ++policy_idx) {
		if (policy[policy_idx].flags & ORANGE_BLOB_POLICY_FOUND) {
			continue;
		}

		if (policy[policy_idx].flags & ORANGE_BLOB_POLICY_REQUIRED) {
			_invalid_table_args_error(table, policy, policy_size, blob,
			"Required policy item '%s' not found in table!", policy[policy_idx].name);
			return -1;
		}

		if (policy[policy_idx].flags & ORANGE_BLOB_POLICY_OPTIONAL) {
			policy[policy_idx].value = NULL;
			continue;
		}

		_invalid_table_args_error(table, policy, policy_size, blob,
			"Invalid flags for policy item '%s'!\n", policy[policy_idx].name);
		return -1;
	}

	return 0;
}
