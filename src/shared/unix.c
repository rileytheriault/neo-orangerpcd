//
// Created by Riley J. Theriault (she/her) on 12/30/26.
// Email: rileyjtheriault@gmail.com
//

#include "shared/unix.h"

#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "internal.h"
#include "crypto/crypto.h"
#include "crypto/sha256.h"

int orange_unix_check_shadow_permissions(const char * shadow_file_path) {
	struct stat st = { 0 };
	if (stat(shadow_file_path, &st) != 0) {
		ERROR("Failed to get permissions for shadow file: %s!\n",
			shadow_file_path);
		return -1;
	}

	if ((st.st_mode & 0777) != 0600) {
		ERROR("Shadow file %s must have 0600 permissions!\n",
			shadow_file_path);
		return -1;
	}

	return 0;
}

int orange_unix_get_password_hash(const char * username, const char * shadow_file_path,
                                  char ** out_hash, orange_unix_hash_type_t /* nullable */ * out_type) {
	if (orange_unix_check_shadow_permissions(shadow_file_path) != 0) {
		return -1;
	}

	FILE * shadow_file = fopen(shadow_file_path, "r");
	if (shadow_file == NULL) {
		ERROR("Failed to load shadow file from %s\n",
			shadow_file_path);
		return -1;
	}

	char line[2048];
	sha256_explicit_bzero(line, sizeof(line));
	char * hash = NULL;
	while (fgets(line, sizeof(line), shadow_file) != NULL) {
		line[strcspn(line, "\r\n")] = '\0';

		char * line_copy = strdup(line);
		if (line_copy == NULL) {
			fclose(shadow_file);
			free(hash);
			sha256_explicit_bzero(line, sizeof(line));
			ERROR("Failed to strdup line!\n");
			return -1;
		}

		char * save_ptr = NULL;
		const char * current_user = strtok_r(line_copy, ":", &save_ptr);

		if (current_user != NULL && strcmp(current_user, username) == 0) {
			const char * hash_token = strtok_r(NULL, ":", &save_ptr);
			if (hash_token != NULL && hash == NULL) {
				hash = strdup(hash_token);
				if (hash == NULL) {
					fclose(shadow_file);
					sha256_explicit_bzero(line, sizeof(line));
					ERROR("Failed to strdup hash!\n");
					return -1;
				}
			}
		}

		sha256_explicit_bzero(line_copy, strlen(line_copy));
		free(line_copy);
	}

	fclose(shadow_file);
	sha256_explicit_bzero(line, sizeof(line));

	if (hash == NULL) {
		ERROR("Failed to fetch password hash for user %s from %s!\n",
			username, shadow_file_path);
		return -1;
	}

	int ret = -1;
	const size_t hash_len = strlen(hash);
	if (hash_len < 3) {
		sha256_explicit_bzero(hash, hash_len);
		free(hash);
		hash = line;
		ret = 1;
	}

	if (crypto_memcmp(hash, "$1$", 3) == 0) {
		if (out_type != NULL) {
			*out_type = ORANGE_UNIX_HASH_TYPE_MD5CRYPT;
		}
		ret = 0;
	}
	if (crypto_memcmp(hash, "$5$", 3) == 0) {
		if (out_type != NULL) {
			*out_type = ORANGE_UNIX_HASH_TYPE_SHA256CRYPT;
		}
		ret = 0;
	}
	if (crypto_memcmp(hash, "$6$", 3) == 0) {
		if (out_type != NULL) {
			*out_type = ORANGE_UNIX_HASH_TYPE_SHA512CRYPT;
		}
		ret = 0;
	}

	if (ret == 0) {
		*out_hash = hash;
	}

	if (ret < 0) {
		sha256_explicit_bzero(hash, strlen(hash));
		free(hash);
	}

	return ret;
}

int orange_unix_get_hash_salt(const char * hash, char * salt_buffer, const size_t salt_buffer_size) {
	if (strncmp(hash, "$1$", 3) != 0 && strncmp(hash, "$5$", 3) != 0 && strncmp(hash, "$6$", 3) != 0) {
		ERROR("Password hash not in Unix md5crypt, sha256crypt or sha512crypt format (missing $1$, $5$ or $6$)!\n");
		return -1;
	}

	const char * last_dollar = strrchr(hash, '$');
	if (last_dollar == NULL) {
		ERROR("Last dollar sign not found in hash!\n");
		return -1;
	}
	const char * second_last_dollar = NULL;
	for (const char * p = last_dollar - 1; p >= hash; --p) {
		if (*p == '$') {
			second_last_dollar = p;
			break;
		}
	}
	if (second_last_dollar == NULL) {
		ERROR("Second last dollar sign not found in hash!\n");
		return -1;
	}

	const char * salt_start = second_last_dollar + 1;
	const size_t salt_length = (size_t)(last_dollar - salt_start);
	if (salt_length >= salt_buffer_size) {
		ERROR("Salt length of %zu characters larger than output buffer size of %zu characters!\n",
			salt_length, salt_buffer_size);
		return -1;
	}
	memcpy(salt_buffer, salt_start, salt_length);
	salt_buffer[salt_length] = '\0';
	return 0;
}