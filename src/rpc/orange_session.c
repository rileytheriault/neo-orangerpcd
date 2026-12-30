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

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <pthread.h>

#include "blobpack/orange_blob.h"

#include "rpc/orange_acl.h"
#include "rpc/orange_session.h"
#include "rpc/orange_group.h"

#include "utils/string.h"
#include "internal.h"

int orange_session_init(struct orange_session * self, struct orange_user /* nullable */ * user,
						struct orange_group * /* nullable */ group, struct orange * ctx,
						const uint64_t timeout_s, const struct orange_string /* nullable */ * sid) {
	self->user = user;
	self->group = group;
	self->ctx = ctx;
	if (sid != NULL) {
		memcpy(&self->sid, sid, sizeof(struct orange_string));
	}

	self->expires_at = (uint64_t)(time(NULL)) + timeout_s;
	self->timeout = timeout_s;

	pthread_mutex_init(&self->lock, NULL);
	pthread_cond_init(&self->deref_signal, NULL);

	return 0;
}

void orange_session_free(struct orange_session * self) {
	if (self == NULL) {
		return;
	}

	pthread_mutex_lock(&self->lock);

	while (self->refs > 0) {
		pthread_cond_wait(&self->deref_signal, &self->lock);
	}

	free(self->sid.ptr);
	self->sid.ptr = NULL;

	pthread_cond_destroy(&self->deref_signal);

	pthread_mutex_unlock(&self->lock);
	pthread_mutex_destroy(&self->lock);
}

void orange_session_inc_refs(struct orange_session * self) {
	pthread_mutex_lock(&self->lock);
	self->refs++;
	pthread_mutex_unlock(&self->lock);
}

void orange_session_dec_refs(struct orange_session * self) {
	pthread_mutex_lock(&self->lock);
	self->refs--;
	pthread_cond_signal(&self->deref_signal);
	pthread_mutex_unlock(&self->lock);
}

static int _check_group_access(struct orange_group * group, const char * scope, const char * object,
							   const char * method, const char * permissions, bool * result) {
	pthread_mutex_lock(&group->lock);

	if (orange_acl_access(&group->permissions, scope, object, method, permissions, result) != 0) {
		pthread_mutex_unlock(&group->lock);
		return -1;
	}

	pthread_mutex_unlock(&group->lock);
	return 0;
}

static int _check_user_access(const struct orange_session * self, const char * scope, const char * object,
						      const char * method, const char * permissions, bool * result) {
	struct orange_user * user = self->user;
	pthread_mutex_lock(&user->lock);

	if (orange_acl_access(&user->permissions, scope, object, method, permissions, result) != 0) {
		pthread_mutex_unlock(&user->lock);
		return -1;
	}

	if (*result) {
		goto success;
	}

	struct orange * ctx = self->ctx;
	pthread_mutex_lock(&ctx->lock);
	for (int i = 0; i < user->ngroups; ++i) {
		const struct orange_group_id gid = { .gid = user->groups[i] };
		size_t group_idx = 0;
		if (orange_hashmap_find(&ctx->groups, &gid, &group_idx) != 0) {
			continue;
		}
		struct orange_group * group = orange_hashmap_get_index_value(&ctx->groups, group_idx, struct orange_group);
		if (_check_group_access(group, scope, object, method, permissions, result) != 0) {
			pthread_mutex_unlock(&ctx->lock);
			pthread_mutex_unlock(&user->lock);
			return -1;
		}
		if (*result) {
			break;
		}
	}
	pthread_mutex_unlock(&ctx->lock);
success:
	pthread_mutex_unlock(&user->lock);
	return 0;
}

int orange_session_access(struct orange_session * self, const char * scope, const char * object,
						  const char * method, const char * permissions, bool * result) {
	pthread_mutex_lock(&self->lock);

	self->expires_at = (uint64_t)(time(NULL)) + self->timeout;

	if (self->group != NULL) {
		if (_check_group_access(self->group, scope, object, method, permissions, result) != 0) {
			goto error;
		}
		if (*result) {
			goto success;
		}
	}

	if (self->user != NULL) {
		if (_check_user_access(self, scope, object, method, permissions, result) != 0) {
			goto error;
		}
		goto success;
	}

	*result = false;

success:
	pthread_mutex_unlock(&self->lock);
	return 0;
error:
	pthread_mutex_unlock(&self->lock);
	return -1;
}

bool orange_session_expired(struct orange_session * self) {
	pthread_mutex_lock(&self->lock);
	const uint64_t current_timestamp = (uint64_t)(time(NULL));
	const uint64_t expires_at = self->expires_at;
	pthread_mutex_unlock(&self->lock);
	return current_timestamp >= expires_at;
}

static void _user_groups_to_blob(const struct orange_session * self, struct orange_blob * blob) {
	orange_blob_put_string(blob, "groups");
	const orange_blob_offset_t array = orange_blob_open_array(blob);
	const struct orange_user * user = self->user;
	struct orange * ctx = self->ctx;
	pthread_mutex_lock(&ctx->lock);
	for (int i = 0; i < user->ngroups; ++i) {
		const struct orange_group_id gid = { .gid = user->groups[i] };
		size_t group_idx = 0;
		if (orange_hashmap_find(&ctx->groups, &gid, &group_idx) != 0) {
			continue;
		}
		struct orange_group * group = orange_hashmap_get_index_value(&ctx->groups, group_idx, struct orange_group);
		pthread_mutex_lock(&group->lock);
		const orange_blob_offset_t group_table = orange_blob_open_table(blob);
		orange_blob_put_string(blob, "gid");
		orange_blob_put_i32(blob, group->gid);
		orange_blob_put_string(blob, "group_name");
		orange_blob_put_string(blob, group->group_name);
		orange_blob_put_string(blob, "acls");
		const orange_blob_offset_t acls_table = orange_blob_open_table(blob);
		orange_acl_to_blob(&group->permissions, blob);
		orange_blob_close_table(blob, acls_table);
		orange_blob_close_table(blob, group_table);
		pthread_mutex_unlock(&group->lock);
	}
	pthread_mutex_unlock(&ctx->lock);
	orange_blob_close_array(blob, array);
}

void orange_session_to_blob(struct orange_session * self, struct orange_blob * blob) {
	pthread_mutex_lock(&self->lock);

	const orange_blob_offset_t table = orange_blob_open_table(blob);
	orange_blob_put_string(blob, "user");
	if (self->user != NULL) {
		pthread_mutex_lock(&self->user->lock);
		const orange_blob_offset_t user_table = orange_blob_open_table(blob);
		orange_blob_put_string(blob, "username");
		orange_blob_put_string(blob, self->user->username.ptr);
		orange_blob_put_string(blob, "acls");
		const orange_blob_offset_t acls_table = orange_blob_open_table(blob);
		orange_acl_to_blob(&self->user->permissions, blob);
		orange_blob_close_table(blob, acls_table);
		_user_groups_to_blob(self, blob);
		orange_blob_close_table(blob, user_table);
		pthread_mutex_unlock(&self->user->lock);
	} else {
		orange_blob_put_null(blob);
	}
	orange_blob_put_string(blob, "group");
	if (self->group != NULL) {
		pthread_mutex_lock(&self->group->lock);
		const orange_blob_offset_t group_table = orange_blob_open_table(blob);
		orange_blob_put_string(blob, "gid");
		orange_blob_put_i32(blob, self->group->gid);
		orange_blob_put_string(blob, "group_name");
		orange_blob_put_string(blob, self->group->group_name);
		orange_blob_put_string(blob, "acls");
		const orange_blob_offset_t acls_table = orange_blob_open_table(blob);
		orange_acl_to_blob(&self->group->permissions, blob);
		orange_blob_close_table(blob, acls_table);
		orange_blob_close_table(blob, group_table);
		pthread_mutex_unlock(&self->group->lock);
	} else {
		orange_blob_put_null(blob);
	}
	orange_blob_close_table(blob, table);

	pthread_mutex_unlock(&self->lock);
}
