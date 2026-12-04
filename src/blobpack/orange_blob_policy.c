//
// Created by Riley J. Theriault (she/her) on 11/20/26.
// Email: rileyjtheriault@gmail.com
//

#include "orange_blob_policy.h"

#include <string.h>

#include "utils/internal.h"

int orange_blob_field_parse_array_values(const struct orange_blob_field * array, struct orange_blob_policy * policy, const size_t policy_size) {
	if (array == NULL || policy == NULL || policy_size == 0) {
		ERROR("blob_field_parse_array_values: Invalid param!\n");
		return -1;
	}

	if (orange_blob_field_type(array) != ORANGE_BLOB_FIELD_ARRAY) {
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

		const uint8_t item_type = orange_blob_field_type(item);
		if (item_type == ORANGE_BLOB_FIELD_INVALID) {
			return -1;
		}

		if (policy[policy_index].value != NULL) {
			return -1;
		}

		const uint8_t policy_type = policy[policy_index].type;
		if (item_type != policy_type && policy_type != ORANGE_BLOB_FIELD_ANY) {
			const bool integer_match = (item_type & ORANGE_BLOB_FIELD_TYPE_INT_MASK) &&
			                           (policy_type & ORANGE_BLOB_FIELD_TYPE_INT_MASK) &&
			                           (item_type <= policy_type);

			const bool float_match = (item_type & ORANGE_BLOB_FIELD_TYPE_FLOAT_MASK) &&
									 (policy_type & ORANGE_BLOB_FIELD_TYPE_FLOAT_MASK) &&
									 (item_type <= policy_type);

			if (!integer_match && !float_match) {
				return -1;
			}
		}

		policy[policy_index].value = item;
		policy_index++;
	}

	if (policy_index < policy_size && policy[policy_index].required) {
		return -1;
	}

	return 0;
}

int orange_blob_field_parse_table_values(const struct orange_blob_field * table, struct orange_blob_policy * policy, const size_t policy_size) {
	if (table == NULL || policy == NULL || policy_size == 0) {
		ERROR("blob_field_parse_table_values: Invalid param!\n");
		return -1;
	}

	if (orange_blob_field_type(table) != ORANGE_BLOB_FIELD_TABLE) {
		ERROR("blob_field_parse_table_values: Invalid param! Blob field is not a table!\n");
		return -1;
	}

	size_t policy_matches = 0;

	for (size_t policy_index = 0; policy_index < policy_size; ++policy_index) {
		const struct orange_blob_field * key = NULL;
		const struct orange_blob_field * value = NULL;

		bool found = false;

		orange_blob_field_for_each_kv(table, key, value) {
			if (policy_matches >= policy_size) {
				break;
			}

			const uint8_t key_type = orange_blob_field_type(key);
			const uint8_t value_type = orange_blob_field_type(value);

			if (key_type != ORANGE_BLOB_FIELD_STRING) {
				return -1;
			}

			if (value_type == ORANGE_BLOB_FIELD_INVALID) {
				return -1;
			}

			const char * key_string = orange_blob_field_get_string(key);

			if (strcmp(key_string, policy[policy_index].name) == 0) {
				const uint8_t policy_type = policy[policy_index].type;
				if (value_type != policy_type && policy_type != ORANGE_BLOB_FIELD_ANY) {
					const bool integer_match = (value_type & ORANGE_BLOB_FIELD_TYPE_INT_MASK) &&
											   (policy_type & ORANGE_BLOB_FIELD_TYPE_INT_MASK) &&
											   (value_type <= policy_type);

					const bool float_match = (value_type & ORANGE_BLOB_FIELD_TYPE_FLOAT_MASK) &&
											 (policy_type & ORANGE_BLOB_FIELD_TYPE_FLOAT_MASK) &&
											 (value_type <= policy_type);

					if (!integer_match && !float_match) {
						return -1;
					}
				}

				policy[policy_index].value = value;
				policy_matches++;
				found = true;

				break;
			}
		}

		if (!found && policy_index < policy_size && policy[policy_index].required) {
			return -1;
		}
	}

	return 0;
}
