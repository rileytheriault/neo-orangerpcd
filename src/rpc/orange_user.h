/*
	JUCI Backend Server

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


#pragma once 

#include <pthread.h>
#include <utype/avl.h>

#include "../utils/string.h"

struct orange_user_acl {
	struct avl_node avl; 
};

struct orange_acl_permission {
	struct orange_string * scope;
	struct orange_string * object_name;
	struct orange_string * method_name;
	struct orange_string * permissions;
};

struct orange_user {
	struct orange_string * username;
	struct avl_tree acl_lists;
	struct orange_hashmap * acls;

	pthread_mutex_t lock; 
}; 

int orange_user_new(struct orange_string * username, struct orange_user * self);
int orange_user_delete(struct orange_user * self);

int orange_user_add_acl(struct orange_user * self, const char * acl);

#define orange_user_for_each_acl(user, var) avl_for_each_element(&(user)->acl_lists, var, avl)
