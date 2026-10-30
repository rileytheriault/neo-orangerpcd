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

	Rewritten by Riley J. Theriault (she/her)
	Email: rileyjtheriault@gmail.com
*/


#include <stdlib.h>
#include <string.h>

#include "../blobpack/blobpack.h"
#include <utype/avl-cmp.h>
#include <pthread.h>

#include "orange_user.h"

#include "../utils/internal.h"

int orange_user_new(const char * username, struct orange_user ** out) {
	if (username == NULL || out == NULL) {
		ERROR("orange_user_new: Param was null!\n");
		return -1;
	}

	struct orange_user * self = calloc(1, sizeof(struct orange_user));

	if (self == NULL) {
		ERROR("orange_user_new: Failed to allocate new orange_user!\n");
		return -1;
	}

	self->username = strdup(username);

	if (self->username == NULL) {
		ERROR("orange_user_new: self->username is null!\n");
		return -1;
	}

	self->avl.key = self->username;
	avl_init(&self->acls, avl_strcmp, false, NULL);

	pthread_mutex_init(&self->lock, NULL);

	*out = self;

	return 0;
}

int orange_user_delete(struct orange_user ** _self) {
	if (_self == NULL || *_self == NULL) {
		ERROR("orange_user_delete: Self is null!\n");
		return -1;
	}

	struct orange_user * self = *_self;

	struct orange_user_acl * acl;
	struct orange_user_acl * nacl;
    avl_remove_all_elements(&self->acls, acl, avl, nacl) {
    	if (acl != NULL) {
    		free(acl);
    	}
    }

	if (self->username != NULL) {
		free(self->username);
	}

	pthread_mutex_destroy(&self->lock);

	if (self != NULL) {
		free(self);
	}

	*_self = NULL;

	return 0;
}

int orange_user_add_acl(struct orange_user * self, const char * acl) {
	pthread_mutex_lock(&self->lock);

	char * name = NULL;
	struct orange_user_acl * node = calloc_a(sizeof(struct orange_user_acl), &name, (strlen(acl) + 1));

	if (node == NULL) {
		ERROR("orange_user_add_acl: Failed to allocate user acl node!\n");
		return -1;
	}

	node->avl.key = strcpy(name, acl);

	if (node->avl.key == NULL) {
		ERROR("orange_user_add_acl: strcopy of acl returned null!\n");
		return -1;
	}

	avl_insert(&self->acls, &node->avl);

	pthread_mutex_unlock(&self->lock);

	return 0;
}


