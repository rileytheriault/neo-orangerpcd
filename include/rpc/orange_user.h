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

#ifndef ORANGERPCD_ORANGE_USER_H
#define ORANGERPCD_ORANGE_USER_H

#include <grp.h>
#include <uci.h>
#include <pthread.h>

#include "orange_acl.h"
#include "utils/string.h"
#include "utils/hashmap.h"
#include "utils/utype/avl.h"

struct orange_user {
	struct orange_string username;
	struct orange_acl permissions;
	gid_t * groups;
	int ngroups;

	bool allow_login;

	bool has_totp;
	uint32_t totp_time_step;
	uint8_t * totp_secret;
	size_t totp_secret_len;

	pthread_mutex_t lock;
};

int orange_user_init(struct orange_user * self, const struct orange_string * username);
void orange_user_free(struct orange_user * self);

int orange_user_load_config(struct orange_user * self, const struct uci_section * section, const char * acl_directory);

int orange_user_add_groups(struct orange_user * self, const struct orange_hashmap * loaded_groups);

int orange_user_add_acl(struct orange_user * self, const char * acl, const char * acl_directory);
int orange_user_add_totp(struct orange_user * self, const char * totp_secret, uint32_t time_step);

int orange_user_set_allow_login(struct orange_user * self, bool allow_login);

#define orange_user_for_each_acl(user, var) avl_for_each_element(&(user)->acl_lists, var, avl)

#endif