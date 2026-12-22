/** :ms-top-comment
*
* REWRITTEN BY: Riley J. Theriault (she/her) in 2026
* EMAIL: rileyjtheriault@gmail.com
*
*          Copyright (C) 2014-2019 Martin Schröder. All rights reserved.
*
* Permission is hereby granted, free of charge, to any person obtaining a copy of
* this software and associated documentation files (the "Software"), to deal in
* the Software without restriction, including without limitation the rights to
* use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
* the Software, and to permit persons to whom the Software is furnished to do so,
* subject to the following conditions:
*
* The above copyright notice and this text, in full, shall be included in all
* copies or substantial portions of the Software.
*
* THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
* IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS
* FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS OR
* COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER
* IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN
* CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.
**/

#include "orange_message.h"

#include "internal.h"

int orange_message_new(struct orange_message ** out) {
	struct orange_message * self = calloc(1, sizeof(struct orange_message));
	if (self == NULL) {
		ERROR("Failed to allocate new orange_message!\n");
		return -1;
	}
	if (orange_blob_init(&self->buf, 0) != 0) {
		ERROR("Blob init failed!\n");
		return -1;
	}
	INIT_LIST_HEAD(&self->list);
	*out = self;
	return 0;
}

void orange_message_delete(struct orange_message ** self) {
	if (self == NULL || *self == NULL) {
		return;
	}
	orange_blob_free(&(*self)->buf);
	free(*self);
	*self = NULL;
}

int orange_message_init(struct orange_message * self) {
	if (orange_blob_init(&self->buf, 0) != 0) {
		ERROR("Blob init failed!\n");
		return -1;
	}
	INIT_LIST_HEAD(&self->list);
	return 0;


}
