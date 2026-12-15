/*
 * REWRITTEN BY: Riley J. Theriault (she/her) in 2026
 * EMAIL: rileyjtheriault@gmail.com
 *
 * Copyright (C) 2011 Felix Fietkau <nbd@openwrt.org>
 * Copyright (C) 2016 Martin Schröder <mkschreder.uk@gmail.com>
 *
 * This program is free software; you can redistribute it and/or modify
 * it under the terms of the GNU Lesser General Public License version 2.1
 * as published by the Free Software Foundation
 *
 * This program is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 * GNU General Public License for more details.
 *
 * REWRITTEN BY: Riley J. Theriault (she/her)
 * EMAIL: rileyjtheriault@gmail.com
 */

#ifndef ORANGERPCD_ORANGE_MESSAGE_H
#define ORANGERPCD_ORANGE_MESSAGE_H

#include <stdint.h>

#include "utils/utype/list.h"
#include "blobpack/orange_blob.h"

struct orange_message {
	struct list_head list; 
	struct orange_blob buf; 
	uint64_t peer;
}; 

int orange_message_new(struct orange_message ** out);
void orange_message_delete(struct orange_message ** self);

static struct orange_blob * orange_message_blob(struct orange_message * self) {
	return &self->buf;
}

#endif