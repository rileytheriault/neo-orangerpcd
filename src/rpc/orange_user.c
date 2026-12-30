/*
	Rewritten by Riley J. Theriault (she/her) in 2026
	Email: rileyjtheriault@gmail.com

	Copyright (C) 2016 Martin K. Schröder <mkschreder.uk@gmail.com>

	Based on code by:
	Copyright (C) 2013 Felix Fietkau <nbd@openwrt.org>
	Copyright (C) 2013-2014 Jo-Philipp Wich <jow@openwrt.org>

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

#include "rpc/orange_user.h"

#include <pwd.h>
#include <errno.h>
#include <grp.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>
#include <unistd.h>

#include "rpc/orange_acl.h"
#include "rpc/orange_group.h"

#include "utils/encoding/base32.h"
#include "utils/string.h"
#include "internal.h"
#include "crypto/sha256.h"
#include "../../include/shared/uci.h"

static int _get_groups(struct orange_user * self) {
	const long sysconf_size = sysconf(_SC_GETPW_R_SIZE_MAX);
	size_t bufsize = sysconf_size > 0 ? sysconf_size : 4096;
	char * buf = malloc(bufsize);
	if (buf == NULL) {
		ERROR("Failed to allocate a %zu byte buffer for getpwnam_r()!\n", bufsize);
		return -1;
	}

	struct passwd pwd = { 0 };
	struct passwd * result = NULL;
	int ret;
	while ((ret = getpwnam_r(self->username.ptr, &pwd, buf, bufsize, &result)) == ERANGE) {
		bufsize *= 2;
		char * resized = realloc(buf, bufsize);
		if (resized == NULL) {
			free(buf);
			ERROR("Failed to resize buffer to %zu bytes for getpwnam_r()!\n", bufsize);
			return -1;
		}
		buf = resized;
	}

	if (ret != 0) {
		free(buf);
		char errbuf[256];
		ERROR("getpwnam_r failed! Error: %s\n", strerror_r(ret, errbuf, sizeof(errbuf)));
		return -1;
	}
	if (result == NULL) {
		free(buf);
		return ENOENT;
	}

	int ngroups = 0;
	getgrouplist(pwd.pw_name, pwd.pw_gid, NULL, &ngroups);
	gid_t * groups = malloc(ngroups * sizeof(gid_t));
	if (groups == NULL) {
		free(buf);
		ERROR("Failed to allocate buffer for groups!\n");
		return -1;
	}
	if (getgrouplist(pwd.pw_name, pwd.pw_gid, groups, &ngroups) < 0) {
		free(groups);
		free(buf);
		ERROR("Failed to get group list for user %s!\n", self->username.ptr);
		return -1;
	}
	self->groups = groups;
	self->ngroups = ngroups;

	free(buf);
	return 0;
}

int orange_user_init(struct orange_user * self, const struct orange_string * username) {
	sha256_explicit_bzero(self, sizeof(struct orange_user));
	if (pthread_mutex_init(&self->lock, NULL) != 0) {
		ERROR("Failed to init pthread mutex!\n");
		return -1;
	}
	memcpy(&self->username, username, sizeof(struct orange_string));
	const int ret = _get_groups(self);
	if (ret != 0) {
		return ret;
	}
	orange_acl_init(&self->permissions);
	return 0;
}

void orange_user_free(struct orange_user * self) {
	pthread_mutex_lock(&self->lock);

	orange_acl_free(&self->permissions);

	free(self->username.ptr);
	if (self->totp_secret != NULL) {
		sha256_explicit_bzero(self->totp_secret, self->totp_secret_len);
		free(self->totp_secret);
		self->totp_secret = NULL;
	}

	free(self->groups);
	self->groups = NULL;

	pthread_mutex_unlock(&self->lock);
	pthread_mutex_destroy(&self->lock);
}

static int _uci_option_to_bool(const struct uci_option * option, const char * section_name) {
	const char * value = option->v.string;
	if (strcmp(value, "0") == 0) {
		return 0;
	}
	if (strcmp(value, "1") == 0) {
		return 1;
	}
	ERROR("Expected UCI option %s.%s.%s value to be '0' (false) or '1' (true), got: '%s'.\n",
		ORANGE_CONFIG_NAME, section_name, option->e.name, value);
	return -1;
}

enum totp_option {
	TOTP_OPTION_ENABLED = 0x80,
	TOTP_OPTION_TIME_STEP = 0x40,
	TOTP_OPTION_SECRET = 0x20,
	TOTP_OPTION_ALL = 0xe0
};

static int _load_totp_option(struct orange_user * self, const struct uci_option * option, const char * section_name) {
	const char * name_pos = option->e.name + 5;
	if (strcmp(name_pos, "enabled") == 0) {
		const int val = _uci_option_to_bool(option, section_name);
		if (val < 0) {
			return -1;
		}
		self->has_totp = (bool)(val);
		return TOTP_OPTION_ENABLED;
	}
	if (strcmp(name_pos, "time_step") == 0) {
		errno = 0;
		const long val = strtol(option->v.string, NULL, 10);
		if (val <= 0 || errno == ERANGE) {
			ERROR("Failed to load TOTP time step for user %s from UCI config!\n", self->username.ptr);
			return -1;
		}
		self->totp_time_step = val;
		return TOTP_OPTION_TIME_STEP;
	}
	if (strcmp(name_pos, "secret") == 0) {
		if (base32_decode(option->v.string, strlen(option->v.string),
			&self->totp_secret, &self->totp_secret_len) != 0) {
			ERROR("TOTP secret must be base32 formatted string!\n");
			return -1;
		}
		return TOTP_OPTION_SECRET;
	}
	ERROR("Unknown TOTP config UCI option: %s.%s.%s!\n", ORANGE_CONFIG_NAME, section_name, option->e.name);
	return -1;
}

int orange_user_load_config(struct orange_user * self, const struct uci_section * section, const char * acl_directory) {
	pthread_mutex_lock(&self->lock);
	const size_t acl_directory_len = strlen(acl_directory);
	uint8_t totp_options = 0;
	struct uci_element * element;
	uci_foreach_element(&section->options, element) {
		const struct uci_option * option = uci_to_option(element);
		switch (option->type) {
			case UCI_TYPE_STRING: {
				if (strncmp(option->e.name, "totp_", 5) == 0) {
					const int ret = _load_totp_option(self, option, section->e.name);
					if (ret < 0) {
						goto error;
					}
					totp_options |= (uint8_t)(ret);
					break;
				}
				if (strcmp(option->e.name, "allow_login") == 0) {
					const int val = _uci_option_to_bool(option, section->e.name);
					if (val < 0) {
						goto error;
					}
					self->allow_login = (bool)(val);
					break;
				}
				ERROR("Unknown string type UCI config option: %s.%s.%s!", ORANGE_CONFIG_NAME,
					section->e.name, option->e.name);
				goto error;
			}
			case UCI_TYPE_LIST: {
				if (strcmp(option->e.name, "acls") == 0) {
					const struct uci_element * list_item;
					uci_foreach_element(&option->v.list, list_item) {
						INFO("Loading acl '%s' for user %s\n", list_item->name, self->username.ptr);
						if (orange_acl_load(&self->permissions, acl_directory, acl_directory_len, list_item->name) != 0) {
							goto error;
						}
					}
					break;
				}
				ERROR("Unknown list type UCI config option: %s.%s.%s!", ORANGE_CONFIG_NAME,
					section->e.name, option->e.name);
				goto error;
			}
		}
	}

	if (totp_options) {
		if (totp_options & TOTP_OPTION_ENABLED) {
			if (self->has_totp && totp_options != TOTP_OPTION_ALL) {
				if (!(totp_options & TOTP_OPTION_SECRET)) {
					ERROR("Failed to load TOTP config for user %s because option %s.%s.totp_secret is missing!\n",
						self->username, ORANGE_CONFIG_NAME, section->e.name);
				}
				if (!(totp_options & TOTP_OPTION_TIME_STEP)) {
					ERROR("Failed to load TOTP config for user %s because option %s.%s.totp_time_step is missing!\n",
						self->username, ORANGE_CONFIG_NAME, section->e.name);
				}
				goto error;
			}
		} else {
			ERROR("Failed to load TOTP config for user %s because option %s.%s.totp_enabled is missing!\n",
				self->username, ORANGE_CONFIG_NAME, section->e.name);
			goto error;
		}
	}

	pthread_mutex_unlock(&self->lock);
	return 0;
error:
	pthread_mutex_unlock(&self->lock);
	return -1;
}

int orange_user_add_acl(struct orange_user * self, const char * acl, const char * acl_directory) {
	return orange_acl_load(&self->permissions, acl_directory, strlen(acl_directory), acl);
}

int orange_user_add_totp(struct orange_user * self, const char * totp_secret, const uint32_t time_step) {
	pthread_mutex_lock(&self->lock);
	self->has_totp = true;
	self->totp_time_step = time_step;
	if (base32_decode(totp_secret, strlen(totp_secret), &self->totp_secret, &self->totp_secret_len) != 0) {
		ERROR("TOTP secret must be base32 formatted string!\n");
		return -1;
	}
	pthread_mutex_unlock(&self->lock);
	return 0;
}

int orange_user_set_allow_login(struct orange_user * self, const bool allow_login) {
	struct orange_blob blob = { 0 };
	if (orange_blob_init(&blob, 0) != 0) {
		return -1;
	}
	pthread_mutex_lock(&self->lock);
	const orange_blob_offset_t config_table = orange_blob_open_table(&blob);
	orange_blob_put_string(&blob, self->username.ptr);
	const orange_blob_offset_t section_table = orange_blob_open_table(&blob);
	orange_blob_put_string(&blob, "allow_login");
	orange_blob_put_string(&blob, allow_login ? "1" : "0");
	orange_blob_close_table(&blob, section_table);
	orange_blob_close_table(&blob, config_table);
	const int ret = orange_uci_modify_sections(ORANGE_CONFIG_NAME,
		orange_blob_offset_to_field(&blob, config_table),
		true, true, NULL);
	orange_blob_free(&blob);
	if (ret == 0) {
		orange_uci_commit(ORANGE_CONFIG_NAME, false, NULL);
		self->allow_login = true;
	}
	pthread_mutex_unlock(&self->lock);
	return ret;
}