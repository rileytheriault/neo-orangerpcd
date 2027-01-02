//
// Created by Riley J. Theriault (she/her) on 12/30/26.
// Email: rileyjtheriault@gmail.com
//

#include "system/unix.h"

#include <errno.h>
#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/file.h>

#include "internal.h"
#include "lib/list.h"
#include "lib/list_merge_sort.h"
#include "crypto/crypto.h"
#include "crypto/sha256.h"

static int orange_unix_aquire_lock(const char * lock_file_path, const int operation) {
	const int fd = open(lock_file_path, O_RDWR | O_CREAT | O_CLOEXEC, 0644);
	if (fd < 0) {
		ERROR("Failed to open account database lock file!\n");
		return -1;
	}
	if (flock(fd, operation) != 0) {
		ERROR("Failed to aquire account database lock!\n");
		close(fd);
		return -1;
	}
	return fd;
}

static int orange_unix_release_lock(const int fd) {
	if (flock(fd, LOCK_UN) != 0) {
		ERROR("Failed to release account database lock!\n");
		close(fd);
		return -1;
	}
	close(fd);
	return 0;
}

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

	const int lock = orange_unix_aquire_lock(ORANGE_ACCOUNT_LOCK_FILE, LOCK_SH);
	if (lock < 0) {
		return -1;
	}

	FILE * shadow_file = fopen(shadow_file_path, "r");
	if (shadow_file == NULL) {
		ERROR("Failed to load shadow file from %s\n",
			shadow_file_path);
		goto error;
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
			goto error;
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
					goto error;
				}
			}
		}

		sha256_explicit_bzero(line_copy, strlen(line_copy));
		free(line_copy);
	}

	fclose(shadow_file);
	sha256_explicit_bzero(line, sizeof(line));

	orange_unix_release_lock(lock);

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
error:
	orange_unix_release_lock(lock);
	return -1;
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

struct id_entry {
	struct list_head list;
	uintmax_t id;
};

static int list_cmp_id(struct list_head * left, struct list_head * right) {
	const struct id_entry * left_entry = list_entry(left, struct id_entry, list);
	const struct id_entry * right_entry = list_entry(right, struct id_entry, list);
	return left_entry->id >= right_entry->id;
}

static void print_errno() {
	char errbuf[512];
	const int err = errno;
	ERROR("Error: %s\n", strerror_r(err, errbuf, sizeof(errbuf)));
}

static int _open_account_files(const char * passwd_path, const char * group_path,
							   const char * shadow_path, FILE ** passwd_file,
							   FILE ** group_file, FILE ** shadow_file) {
	*passwd_file = fopen(passwd_path, "r");
	if (*passwd_file == NULL) {
		ERROR("Failed to open %s for reading!\n", passwd_path);
		print_errno();
		return -1;
	}
	*group_file = fopen(group_path, "r");
	if (*group_file == NULL) {
		ERROR("Failed to open %s for reading!\n", group_path);
		print_errno();
		goto close_passwd;
	}
	*shadow_file = fopen(shadow_path, "r");
	if (*shadow_file == NULL) {
		ERROR("Failed to open %s for reading!\n", shadow_path);
		print_errno();
		goto close_group;
	}
	return 0;
close_group:
	fclose(*group_file);
close_passwd:
	fclose(*passwd_file);
	return -1;
}

static int _close_account_files(FILE * passwd_file, FILE * group_file, FILE * shadow_file,
								const char * passwd_path, const char * group_path,
								const char * shadow_path) {
	int ret = 0;
	if (fclose(shadow_file) != 0) {
		ERROR("Failed to close %s!\n", shadow_path);
		print_errno();
		ret = -1;
	}
	if (fclose(group_file) != 0) {
		ERROR("Failed to close %s!\n", group_path);
		print_errno();
		ret = -1;
	}
	if (fclose(passwd_file) != 0) {
		ERROR("Failed to close %s!\n", passwd_path);
		print_errno();
		ret = -1;
	}
	return ret;
}

static int _create_account_temps(char * passwd_tmp_path, char * group_tmp_path,
								 char * shadow_tmp_path, int * passwd_tmp,
								 int * group_tmp, int * shadow_tmp) {
	*passwd_tmp = mkstemp(passwd_tmp_path);
	if (*passwd_tmp < 0) {
		ERROR("Failed to create temp file: %s!\n", passwd_tmp_path);
		print_errno();
		return -1;
	}
	if (fchmod(*passwd_tmp, 0644) != 0) {
		ERROR("Failed to set permissions for temp file: %s!\n", passwd_tmp_path);
		print_errno();
		goto close_passwd_tmp;
	}
	*group_tmp = mkstemp(group_tmp_path);
	if (*group_tmp < 0) {
		ERROR("Failed to create temp file: %s!\n", group_tmp_path);
		print_errno();
		goto close_passwd_tmp;
	}
	if (fchmod(*group_tmp, 0644) != 0) {
		ERROR("Failed to set permissions for temp file: %s!\n", passwd_tmp_path);
		print_errno();
		goto close_group_tmp;
	}
	*shadow_tmp = mkstemp(shadow_tmp_path);
	if (*shadow_tmp < 0) {
		ERROR("Failed to create temp file: %s!\n", group_tmp_path);
		print_errno();
		goto close_group_tmp;
	}
	if (fchmod(*shadow_tmp, 0600) != 0) {
		ERROR("Failed to set permissions for temp file for saving %s!\n", shadow_tmp_path);
		print_errno();
		goto close_shadow_tmp;
	}
	return 0;
close_shadow_tmp:
	close(*shadow_tmp);
close_group_tmp:
	close(*group_tmp);
close_passwd_tmp:
	close(*passwd_tmp);
	return -1;
}

static int _close_account_temps(const char * passwd_tmp_path, const char * group_tmp_path,
								const char * shadow_tmp_path, const int passwd_tmp,
								const int group_tmp, const int shadow_tmp) {
	int ret = 0;
	if (close(shadow_tmp) != 0) {
		ERROR("Failed to close %s!\n", shadow_tmp_path);
		print_errno();
		ret = -1;
	}
	if (close(group_tmp) != 0) {
		ERROR("Failed to close %s!\n", group_tmp_path);
		print_errno();
		ret = -1;
	}
	if (close(passwd_tmp) != 0) {
		ERROR("Failed to close %s!\n", passwd_tmp_path);
		print_errno();
		ret = -1;
	}
	return ret;
}

static int _delete_account_temps(const char * passwd_tmp_path, const char * group_tmp_path,
								 const char * shadow_tmp_path) {
	int ret = 0;
	if (unlink(shadow_tmp_path) != 0) {
		ERROR("Failed to delete temp file: %s!\n", shadow_tmp_path);
		print_errno();
		ret = -1;
	}
	if (unlink(group_tmp_path) != 0) {
		ERROR("Failed to delete temp file: %s!\n", group_tmp_path);
		print_errno();
		ret = -1;
	}
	if (unlink(passwd_tmp_path) != 0) {
		ERROR("Failed to delete temp file: %s!\n", passwd_tmp_path);
		print_errno();
		ret = -1;
	}
	return ret;
}

static int _rename_account_temps(const char * passwd_tmp_path, const char * group_tmp_path,
								 const char * shadow_tmp_path, const char * passwd_path,
								 const char * group_path, const char * shadow_path) {
	if (rename(passwd_tmp_path, passwd_path) != 0) {
		ERROR("Failed to replace %s with modified temp file: %s!", passwd_path, passwd_tmp_path);
		print_errno();
		if (unlink(shadow_tmp_path) != 0) {
			ERROR("Failed to delete temp file: %s!\n", shadow_tmp_path);
		}
		if (unlink(group_tmp_path) != 0) {
			ERROR("Failed to delete temp file: %s!\n", group_tmp_path);
		}
		return -1;
	}
	if (rename(group_tmp_path, group_path) != 0) {
		ERROR("Failed to replace %s with modified temp file: %s!", group_path, group_tmp_path);
		print_errno();
		if (unlink(shadow_tmp_path) != 0) {
			ERROR("Failed to delete temp file: %s!\n", shadow_tmp_path);
		}
		return -1;
	}
	if (rename(shadow_tmp_path, shadow_path) != 0) {
		ERROR("Failed to replace %s with modified temp file: %s!", shadow_path, shadow_tmp_path);
		print_errno();
		return -1;
	}
	return 0;
}

static int _write_tmp(const int fd, const void * src, size_t n, const char * dst_path) {
	do {
		const ssize_t written = write(fd, src, n);
		if (written < 0) {
			ERROR("Failed to write to temp file: %s!\n", dst_path);
			print_errno();
			return -1;
		}
		n -= written;
		src += written;
	} while (n > 0);
	return 0;
}

static int _parse_passwd_entries(char * line, const size_t line_size, FILE * passwd_file,
						         const int passwd_tmp, const char * passwd_path,
						         const char * passwd_tmp_path, const char * username,
						         struct list_head * taken_ids) {
	sha256_explicit_bzero(line, line_size);
	char * line_copy = NULL;
	errno = 0;
	while (fgets(line, line_size, passwd_file) != NULL) {
		const size_t line_len = strcspn(line, "\r\n");
		line[line_len] = '\n';
		if (_write_tmp(passwd_tmp, line, line_len + 1, passwd_tmp_path) != 0) {
			goto error;
		}
		line[line_len] = '\0';
		line_copy = strdup(line);
		if (line_copy == NULL) {
			ERROR("Failed to strdup line!\n");
			goto error;
		}
		char * save_ptr = NULL;
		const char * current_user = strtok_r(line_copy, ":", &save_ptr);
		if (current_user == NULL) {
			goto skip_passwd_line;
		}
		if (strcmp(current_user, username) == 0) {
			ERROR("User '%s' already exists!\n", username);
			goto error;
		}
		const char * password = strtok_r(NULL, ":", &save_ptr);
		if (password == NULL) {
			goto skip_passwd_line;
		}
		const char * uid_str = strtok_r(NULL, ":", &save_ptr);
		if (uid_str == NULL) {
			goto skip_passwd_line;
		}
		errno = 0;
		char * end;
		const long long uid = strtoll(uid_str, &end, 10);
		if (errno != ERANGE && uid >= ORANGE_MIN_UID && uid <= ORANGE_MAX_UID) {
			struct id_entry * uid_entry = calloc(1, sizeof(struct id_entry));
			if (uid_entry == NULL) {
				ERROR("Failed to allocate new uid entry!\n");
				goto error;
			}
			uid_entry->id = (uintmax_t)(uid);
			list_add_tail(&uid_entry->list, taken_ids);
		}
		const char * gid_str = strtok_r(NULL, ":", &save_ptr);
		if (gid_str == NULL) {
			goto skip_passwd_line;
		}
		errno = 0;
		const long long gid = strtoll(gid_str, &end, 10);
		if (errno != ERANGE && gid >= ORANGE_MIN_UID && gid <= ORANGE_MAX_UID) {
			struct id_entry * gid_entry = calloc(1, sizeof(struct id_entry));
			if (gid_entry == NULL) {
				ERROR("Failed to allocate new gid entry!\n");
				goto error;
			}
			gid_entry->id = (uintmax_t)(gid);
			list_add_tail(&gid_entry->list, taken_ids);
		}
skip_passwd_line:
		sha256_explicit_bzero(line_copy, strlen(line_copy));
		free(line_copy);
		line_copy = NULL;
	}
	if (ferror(passwd_file)) {
		ERROR("Error while reading %s!\n", passwd_path);
		print_errno();
		return -1;
	}
	return 0;
error:
	if (line_copy != NULL) {
		sha256_explicit_bzero(line_copy, strlen(line_copy));
		free(line_copy);
	}
	return -1;
}

static int _parse_group_entries(char * line, const size_t line_size, FILE * group_file,
								const int group_tmp, const char * group_path,
								const char * group_tmp_path, const char * username,
								struct list_head * taken_ids) {
	sha256_explicit_bzero(line, line_size);
	char * line_copy = NULL;
	errno = 0;
	while (fgets(line, line_size, group_file) != NULL) {
		const size_t line_len = strcspn(line, "\r\n");
		line[line_len] = '\n';
		if (_write_tmp(group_tmp, line, line_len + 1, group_tmp_path) != 0) {
			goto error;
		}
		line[line_len] = '\0';
		line_copy = strdup(line);
		if (line_copy == NULL) {
			ERROR("Failed to strdup line!\n");
			goto error;
		}
		char * save_ptr = NULL;
		const char * current_group = strtok_r(line_copy, ":", &save_ptr);
		if (current_group == NULL) {
			goto skip_group_line;
		}
		if (strcmp(current_group, username) == 0) {
			ERROR("Group name '%s' is taken!\n", username);
			goto error;
		}
		const char * password = strtok_r(NULL, ":", &save_ptr);
		if (password == NULL) {
			goto skip_group_line;
		}
		const char * gid_str = strtok_r(NULL, ":", &save_ptr);
		if (gid_str == NULL) {
			goto skip_group_line;
		}
		const size_t gid_str_len = strlen(gid_str);
		errno = 0;
		char * end;
		const long long gid = strtoll(gid_str, &end, 10);
		if (errno != ERANGE && gid >= ORANGE_MIN_UID && gid <= ORANGE_MAX_UID) {
			struct id_entry * gid_entry = calloc(1, sizeof(struct id_entry));
			if (gid_entry == NULL) {
				ERROR("Failed to allocate new gid entry!\n");
				goto error;
			}
			gid_entry->id = (uintmax_t)(gid);
			list_add_tail(&gid_entry->list, taken_ids);
		}
skip_group_line:
		sha256_explicit_bzero(line_copy, strlen(line_copy));
		free(line_copy);
		line_copy = NULL;
	}
	if (ferror(group_file)) {
		ERROR("Error while reading %s!\n", group_path);
		print_errno();
		return -1;
	}
	return 0;
error:
	if (line_copy != NULL) {
		sha256_explicit_bzero(line_copy, strlen(line_copy));
		free(line_copy);
	}
	return -1;
}

static int _parse_shadow_entries(char * line, const size_t line_size, FILE * shadow_file,
						 		 const int shadow_tmp, const char * shadow_path,
						 		 const char * shadow_tmp_path, const char * username,
						 		 struct list_head * taken_ids) {
	sha256_explicit_bzero(line, line_size);
	char * line_copy = NULL;
	errno = 0;
	while (fgets(line, line_size, shadow_file) != NULL) {
		const size_t line_len = strcspn(line, "\r\n");
		line[line_len] = '\n';
		if (_write_tmp(shadow_tmp, line, line_len + 1, shadow_tmp_path) != 0) {
			goto error;
		}
		line[line_len] = '\0';
		line_copy = strdup(line);
		if (line_copy == NULL) {
			ERROR("Failed to strdup line!\n");
			goto error;
		}
		char * save_ptr = NULL;
		const char * current_user = strtok_r(line_copy, ":", &save_ptr);
		if (current_user == NULL) {
			goto skip_shadow_line;
		}
		if (strcmp(current_user, username) == 0) {
			ERROR("User '%s' already exists!\n", username);
			goto error;
		}
skip_shadow_line:
		sha256_explicit_bzero(line_copy, strlen(line_copy));
		free(line_copy);
		line_copy = NULL;
	}
	if (ferror(shadow_file)) {
		ERROR("Error while reading %s!\n", shadow_path);
		print_errno();
		return -1;
	}
	return 0;
error:
	if (line_copy != NULL) {
		sha256_explicit_bzero(line_copy, strlen(line_copy));
		free(line_copy);
	}
	return -1;
}

int orange_unix_add_account(const char * username, const char * passwd_path,
							const char * group_path, const char * shadow_path) {
	int ret = 0;
	const int lock = orange_unix_aquire_lock(ORANGE_ACCOUNT_LOCK_FILE, LOCK_EX);
	if (lock < 0) {
		return -1;
	}

	FILE * passwd_file, * group_file, * shadow_file;
	if (_open_account_files(passwd_path, group_path, shadow_path,
		&passwd_file, &group_file, &shadow_file) != 0) {
		ret = -1;
		goto release_lock;
	}

	char passwd_tmp_path[] = "/etc/.passwd.XXXXXX";
	char group_tmp_path[] = "/etc/.group.XXXXXX";
	char shadow_tmp_path[] = "/etc/.shadow.XXXXXX";
	int passwd_tmp, group_tmp, shadow_tmp;
	if (_create_account_temps(passwd_tmp_path, group_tmp_path, shadow_tmp_path,
		&passwd_tmp, &group_tmp, &shadow_tmp) != 0) {
		ret = -1;
		goto close_account_files;
	}

	LIST_HEAD(taken_ids);
	struct id_entry * id_entry;
	struct id_entry * tmp_id_entry;

	char line[2048];
	char * line_copy = NULL;
	if (_parse_passwd_entries(line, sizeof(line), passwd_file, passwd_tmp,
		passwd_path, passwd_tmp_path, username, &taken_ids) != 0) {
		ret = -1;
		goto read_fail;
	}
	if (_parse_group_entries(line, sizeof(line), group_file, group_tmp,
		group_path, group_tmp_path, username, &taken_ids) != 0) {
		ret = -1;
		goto read_fail;
	}
	if (_parse_shadow_entries(line, sizeof(line), shadow_file, shadow_tmp,
		shadow_path, shadow_tmp_path, username, &taken_ids) != 0) {
		ret = -1;
		goto read_fail;
	}
	sha256_explicit_bzero(line, sizeof(line));

	list_merge_sort(&taken_ids, list_cmp_id);

	intmax_t new_uid = -1;
	intmax_t cur_uid = ORANGE_MIN_UID - 1;
	if (list_empty(&taken_ids)) {
		new_uid = ORANGE_MIN_UID;
	}
	list_for_each_entry_safe(id_entry, tmp_id_entry, &taken_ids, list) {
		DEBUG("%ju\n", id_entry->id);
		if (new_uid == -1) {
			if ((intmax_t)(id_entry->id) - cur_uid > 1) {
				new_uid = cur_uid + 1;
			}
			cur_uid = id_entry->id;
		}
		free(id_entry);
	}
	INIT_LIST_HEAD(&taken_ids);
	if (new_uid == -1) {
		if (cur_uid < ORANGE_MAX_UID) {
			new_uid = cur_uid + 1;
		} else {
			ERROR("No free user ids in range %u to %u!\n", ORANGE_MIN_UID, ORANGE_MAX_UID);
			ret = -1;
			goto no_free_uids;
		}
	}

	if (_close_account_files(passwd_file, group_file, shadow_file,
		passwd_path, group_path, shadow_path) != 0) {
		ret = -1;
		goto write_fail;
	}

	int snprintf_ret = snprintf(line, sizeof(line),
		"%s:x:%ji:%ji:%s:/var:/bin/false\n", username, new_uid, new_uid, username);
	if (snprintf_ret < 0 || snprintf_ret >= sizeof(line)) {
		ERROR("Failed to format new %s entry!\n", passwd_path);
		ret = -1;
		goto write_fail;
	}
	if (_write_tmp(passwd_tmp, line, snprintf_ret, passwd_tmp_path) != 0) {
		ret = -1;
		goto write_fail;
	}
	snprintf_ret = snprintf(line, sizeof(line),
		"%s:x:%ji:%s\n", username, new_uid, username);
	if (snprintf_ret < 0 || snprintf_ret >= sizeof(line)) {
		ERROR("Failed to format new %s entry!\n", group_path);
		ret = -1;
		goto write_fail;
	}
	if (_write_tmp(group_tmp, line, snprintf_ret, group_tmp_path) != 0) {
		ret = -1;
		goto write_fail;
	}
	snprintf_ret = snprintf(line, sizeof(line), "%s:x:0:0:99999:7:::\n", username);
	if (snprintf_ret < 0 || snprintf_ret >= sizeof(line)) {
		ERROR("Failed to format new %s entry!\n", shadow_path);
		ret = -1;
		goto write_fail;
	}
	if (_write_tmp(shadow_tmp, line, snprintf_ret, shadow_tmp_path) != 0) {
		ret = -1;
		goto write_fail;
	}

	if (_close_account_temps(passwd_tmp_path, group_tmp_path, shadow_tmp_path,
		passwd_tmp, group_tmp, shadow_tmp) != 0) {
		_delete_account_temps(passwd_tmp_path, group_tmp_path, shadow_tmp_path);
		ret = -1;
		goto release_lock;
	}

	ret = _rename_account_temps(passwd_tmp_path, group_tmp_path, shadow_tmp_path,
		passwd_path, group_path, shadow_path);
	goto release_lock;
write_fail:
	_close_account_temps(passwd_tmp_path, group_tmp_path, shadow_tmp_path,
		passwd_tmp, group_tmp, shadow_tmp);
	_delete_account_temps(passwd_tmp_path, group_tmp_path, shadow_tmp_path);
	goto release_lock;
read_fail:
	if (line_copy != NULL) {
		sha256_explicit_bzero(line_copy, strlen(line_copy));
		free(line_copy);
		line_copy = NULL;
	}
	sha256_explicit_bzero(line, sizeof(line));
	list_for_each_entry_safe(id_entry, tmp_id_entry, &taken_ids, list) {
		free(id_entry);
	}
no_free_uids:
	_close_account_temps(passwd_tmp_path, group_tmp_path, shadow_tmp_path,
		passwd_tmp, group_tmp, shadow_tmp);
	_delete_account_temps(passwd_tmp_path, group_tmp_path, shadow_tmp_path);
close_account_files:
	_close_account_files(passwd_file, group_file, shadow_file,
		passwd_path, group_path, shadow_path);
release_lock:
	orange_unix_release_lock(lock);
	return ret;
}

static int _remove_user_entry(char * line, const size_t line_size, FILE * file,
							  const int tmp, const char * path,
							  const char * tmp_path, const char * username) {
	sha256_explicit_bzero(line, line_size);
	char * line_copy = NULL;
	int ret = 1;
	errno = 0;
	while (fgets(line, line_size, file) != NULL) {
		const size_t line_len = strcspn(line, "\r\n");
		line[line_len] = '\0';
		line_copy = strdup(line);
		if (line_copy == NULL) {
			ERROR("Failed to strdup line!\n");
			goto error;
		}
		char * save_ptr = NULL;
		const char * current_user = strtok_r(line_copy, ":", &save_ptr);
		if (current_user == NULL) {
			goto skip_line;
		}
		if (strcmp(current_user, username) == 0) {
			ret = 0;
			goto skip_line;
		}
		line[line_len] = '\n';
		if (_write_tmp(tmp, line, line_len + 1, tmp_path) != 0) {
			goto error;
		}
		line[line_len] = '\0';
skip_line:
		sha256_explicit_bzero(line_copy, strlen(line_copy));
		free(line_copy);
		line_copy = NULL;
	}
	if (ferror(file)) {
		ERROR("Error while reading %s!\n", path);
		print_errno();
		return -1;
	}
	return ret;
error:
	if (line_copy != NULL) {
		sha256_explicit_bzero(line_copy, strlen(line_copy));
		free(line_copy);
	}
	return -1;
}

int orange_unix_delete_account(const char * username, const char * passwd_path,
							   const char * group_path, const char * shadow_path) {
	int ret = 0;
	const int lock = orange_unix_aquire_lock(ORANGE_ACCOUNT_LOCK_FILE, LOCK_EX);
	if (lock < 0) {
		return -1;
	}

	FILE * passwd_file, * group_file, * shadow_file;
	if (_open_account_files(passwd_path, group_path, shadow_path,
		&passwd_file, &group_file, &shadow_file) != 0) {
		ret = -1;
		goto release_lock;
	}

	char passwd_tmp_path[] = "/etc/.passwd.XXXXXX";
	char group_tmp_path[] = "/etc/.group.XXXXXX";
	char shadow_tmp_path[] = "/etc/.shadow.XXXXXX";
	int passwd_tmp, group_tmp, shadow_tmp;
	if (_create_account_temps(passwd_tmp_path, group_tmp_path, shadow_tmp_path,
		&passwd_tmp, &group_tmp, &shadow_tmp) != 0) {
		ret = -1;
		goto close_account_files;
	}

	char line[2048];
	char * line_copy = NULL;
	if (_remove_user_entry(line, sizeof(line), passwd_file, passwd_tmp,
		passwd_path, passwd_tmp_path, username) != 0) {
		ret = -1;
		goto read_fail;
	}
	if (_remove_user_entry(line, sizeof(line), group_file, group_tmp,
		group_path, group_tmp_path, username) != 0) {
		ret = -1;
		goto read_fail;
	}
	if (_remove_user_entry(line, sizeof(line), shadow_file, shadow_tmp,
		shadow_path, shadow_tmp_path, username) != 0) {
		ret = -1;
		goto read_fail;
	}
	sha256_explicit_bzero(line, sizeof(line));

	if (_close_account_files(passwd_file, group_file, shadow_file,
		passwd_path, group_path, shadow_path) != 0) {
		ret = -1;
		goto read_fail;
	}
	if (_close_account_temps(passwd_tmp_path, group_tmp_path, shadow_tmp_path,
		passwd_tmp, group_tmp, shadow_tmp) != 0) {
		_delete_account_temps(passwd_tmp_path, group_tmp_path, shadow_tmp_path);
		ret = -1;
		goto release_lock;
	}

	ret = _rename_account_temps(passwd_tmp_path, group_tmp_path, shadow_tmp_path,
		passwd_path, group_path, shadow_path);
	goto release_lock;
read_fail:
	_close_account_temps(passwd_tmp_path, group_tmp_path, shadow_tmp_path,
		passwd_tmp, group_tmp, shadow_tmp);
	_delete_account_temps(passwd_tmp_path, group_tmp_path, shadow_tmp_path);
close_account_files:
	_close_account_files(passwd_file, group_file, shadow_file,
		passwd_path, group_path, shadow_path);
release_lock:
	orange_unix_release_lock(lock);
	return ret;
}