//
// Created by Riley J. Theriault (she/her) on 10/27/26.
// Email: rileyjtheriault@gmail.com
//

#include "hashmap.h"

#include <stdlib.h>
#include <string.h>
#include <stdbool.h>

#include "internal.h"
#include "crypto/sha256.h"

uint64_t noncryptographic_hash(const void * ptr, const size_t size) {
    if (ptr == NULL) {
        return 0;
    }

    uint64_t hash = size ^ 0x9e3779b97f4a7c15ull;
    const uint8_t * input = (const uint8_t *)(ptr);
    size_t bytes_hashed = 0;

    for (; bytes_hashed + sizeof(uint64_t) <= size; bytes_hashed += sizeof(uint64_t)) {
        uint64_t chunk = 0;
        memcpy(&chunk, input + bytes_hashed, sizeof(uint64_t));

        hash ^= chunk;
        hash *= 0x9e3779b97f4a7c15ull;
        hash ^= (hash << 33) | (hash >> 31);
        hash *= 0xff51afd7ed558ccdull;
        hash ^= (hash << 29) | (hash >> 35);
        hash *= 0xc949d7c7509e6557ull;
        hash ^= (hash << 33) | (hash >> 31);
    }

    for (; bytes_hashed + sizeof(uint32_t) <= size; bytes_hashed += sizeof(uint32_t)) {
        uint32_t chunk = 0;
        memcpy(&chunk, input + bytes_hashed, sizeof(uint32_t));

        hash ^= chunk;
        hash *= 0x9e3779b97f4a7c15ull;
        hash ^= (hash << 33) | (hash >> 31);
        hash *= 0xff51afd7ed558ccdull;
        hash ^= (hash << 29) | (hash >> 35);
        hash *= 0xc949d7c7509e6557ull;
        hash ^= (hash << 33) | (hash >> 31);
    }

    for (; bytes_hashed + sizeof(uint8_t) <= size; bytes_hashed += sizeof(uint8_t)) {
        hash ^= input[bytes_hashed];
        hash *= 0x9e3779b97f4a7c15ull;
        hash ^= (hash << 33) | (hash >> 31);
        hash *= 0xff51afd7ed558ccdull;
        hash ^= (hash << 29) | (hash >> 35);
        hash *= 0xc949d7c7509e6557ull;
        hash ^= (hash << 33) | (hash >> 31);
    }

    hash *= 0x9e3779b97f4a7c15ull;
    hash ^= (hash << 33) | (hash >> 31);

    return hash;
}

static uint8_t _get_h2(const uint64_t hash) {
    return (uint8_t)((hash >> (64 - 7)) & 0xff);
}

static int _probe(const struct orange_hashmap * self, const void * key, size_t idx, const uint8_t target_h2, size_t * out_idx, uint8_t * out_h2) {
    if (self == NULL || key == NULL || out_idx == NULL || out_h2 == NULL) {
        return -1;
    }

    const size_t mask = self->capacity - 1;

    bool found_deleted = false;
    size_t deleted_idx = 0;

    while (true) {
        const uint8_t c = self->controls[idx];

        if (c == target_h2) {
            if (self->equ(key, orange_hashmap_get_index_key(self, idx, void))) {
                *out_idx = idx;
                *out_h2 = c;

                return 0;
            }
        } else if (c == ORANGE_HASHMAP_EMPTY) {
            if (found_deleted) {
                *out_idx = deleted_idx;
                *out_h2 = ORANGE_HASHMAP_DELETED;

                return 1;
            }

            *out_idx = idx;
            *out_h2 = ORANGE_HASHMAP_EMPTY;

            return 1;
        } else if (c == ORANGE_HASHMAP_DELETED && !found_deleted) {
            found_deleted = true;
            deleted_idx = idx;
        }

        idx = (idx + 1) & mask;
    }

    return -1;
}

static int _emplace_internal(struct orange_hashmap * self, const void * key, const void * value) {
    if (self == NULL || key == NULL || value == NULL) {
        return -1;
    }

    const uint64_t hash = self->hash(key);
    const uint8_t target_h2 = _get_h2(hash);

    const size_t mask = self->capacity - 1;
    size_t idx = (size_t)(hash & (uint64_t)(mask));

    while (self->controls[idx] < ORANGE_HASHMAP_EMPTY) {
        idx = (idx + 1) & mask;
    }

    self->controls[idx] = target_h2;

    memcpy(orange_hashmap_get_index_key(self, idx, void), key, self->key_size);
    memcpy(orange_hashmap_get_index_value(self, idx, void), value, self->value_size);

    self->size++;

    return 0;
}

static int _do_rehash(struct orange_hashmap * self, const size_t new_capacity) {
    if (self == NULL || self->controls == NULL || self->slots == NULL) {
        return -1;
    }

    if (new_capacity == 0) {
        return -1;
    }

    const size_t item_size = self->key_size + self->value_size;

    uint8_t * new_controls = calloc(new_capacity, sizeof(uint8_t));
    if (new_controls == NULL) {
        return -1;
    }

    void * new_slots = calloc(new_capacity, item_size);
    if (new_slots == NULL) {
        free(new_controls);
        return -1;
    }

    memset(new_controls, ORANGE_HASHMAP_EMPTY, new_capacity);

    uint8_t * old_controls = self->controls;
    uint8_t * old_slots = (uint8_t *)(self->slots);
    const size_t old_capacity = self->capacity;

    self->controls = new_controls;
    self->slots = new_slots;
    self->capacity = new_capacity;
    self->tombstones = 0;
    self->size = 0;

    for (size_t i = 0; i < old_capacity; ++i) {
        if (old_controls[i] < ORANGE_HASHMAP_EMPTY) {
            const uint8_t * slot = old_slots + (i * item_size);
            _emplace_internal(self, slot, slot + self->key_size);
        }
    }

    memset(old_controls, ORANGE_HASHMAP_EMPTY, old_capacity);;
    free(old_controls);
    old_controls = NULL;

    sha256_explicit_bzero(old_slots, old_capacity * item_size);
    free(old_slots);
    old_slots = NULL;

    return 0;
}

static int _check_rehash(struct orange_hashmap * self) {
    if (self == NULL) {
        return -1;
    }

    if (self->size + self->tombstones >= (self->capacity - (self->capacity >> 3))) {
        return _do_rehash(self, self->capacity * ORANGE_HASHMAP_RESIZE_FACTOR);
    }

    return 0;
}

int orange_hashmap_new(struct orange_hashmap ** self, const size_t key_size, const size_t value_size,
                       bool (*equ)(const void *, const void *), uint64_t (*hash)(const void *)) {
    if (self == NULL || key_size == 0 || equ == NULL || hash == NULL) {
        return -1;
    }

    struct orange_hashmap * hashmap = calloc(1, sizeof(struct orange_hashmap));
    if (hashmap == NULL) {
        return -1;
    }

    const size_t item_size = key_size + value_size;

    hashmap->controls = calloc(ORANGE_HASHMAP_STARTING_SIZE, sizeof(uint8_t));
    if (hashmap->controls == NULL) {
        return -1;
    }

    hashmap->slots = calloc(ORANGE_HASHMAP_STARTING_SIZE, item_size);
    if (hashmap->slots == NULL) {
        return -1;
    }

    memset(hashmap->controls, ORANGE_HASHMAP_EMPTY, ORANGE_HASHMAP_STARTING_SIZE);

    hashmap->size = 0;
    hashmap->capacity = ORANGE_HASHMAP_STARTING_SIZE;
    hashmap->tombstones = 0;
    hashmap->key_size = key_size;
    hashmap->value_size = value_size;
    hashmap->equ = equ;
    hashmap->hash = hash;

    *self = hashmap;

    return 0;
}

int orange_hashmap_delete(struct orange_hashmap ** self) {
    if (self == NULL || *self == NULL) {
        return -1;
    }

    struct orange_hashmap * hashmap = *self;

    if (hashmap->controls != NULL) {
        free(hashmap->controls);
        hashmap->controls = NULL;
    }

    if (hashmap->slots != NULL) {
        free(hashmap->slots);
        hashmap->slots = NULL;
    }

    hashmap->size = 0;
    hashmap->capacity = 0;
    hashmap->tombstones = 0;

    if (hashmap != NULL) {
        free(hashmap);
    }

    *self = NULL;

    return 0;
}

int orange_hashmap_init(struct orange_hashmap * hashmap, size_t key_size, size_t value_size,
                        bool (*equ)(const void *, const void *), uint64_t (*hash)(const void *)) {
    if (hashmap == NULL || key_size == 0 || equ == NULL || hash == NULL) {
        return -1;
    }

    const size_t item_size = key_size + value_size;

    hashmap->controls = calloc(ORANGE_HASHMAP_STARTING_SIZE, sizeof(uint8_t));
    if (hashmap->controls == NULL) {
        return -1;
    }

    hashmap->slots = calloc(ORANGE_HASHMAP_STARTING_SIZE, item_size);
    if (hashmap->slots == NULL) {
        return -1;
    }

    memset(hashmap->controls, ORANGE_HASHMAP_EMPTY, ORANGE_HASHMAP_STARTING_SIZE);

    hashmap->size = 0;
    hashmap->capacity = ORANGE_HASHMAP_STARTING_SIZE;
    hashmap->tombstones = 0;
    hashmap->key_size = key_size;
    hashmap->value_size = value_size;
    hashmap->equ = equ;
    hashmap->hash = hash;

    return 0;
}

int orange_hashmap_free(struct orange_hashmap * hashmap) {
    if (hashmap == NULL) {
        return -1;
    }

    if (hashmap->controls != NULL) {
        free(hashmap->controls);
        hashmap->controls = NULL;
    }

    if (hashmap->slots != NULL) {
        free(hashmap->slots);
        hashmap->slots = NULL;
    }

    hashmap->size = 0;
    hashmap->capacity = 0;
    hashmap->tombstones = 0;

    return 0;
}

int orange_hashmap_resize(struct orange_hashmap * hashmap, const size_t new_capacity) {
    if (hashmap->capacity < new_capacity) {
        return -1;
    }
    return _do_rehash(hashmap, new_capacity);
}

int orange_hashmap_find(const struct orange_hashmap * hashmap, const void * key, size_t * out_idx) {
    if (hashmap == NULL || key == NULL || out_idx == NULL || hashmap->capacity == 0 || hashmap->controls == NULL || hashmap->slots == NULL) {
        return -1;
    }

    const uint64_t hash = hashmap->hash(key);
    const uint8_t target_h2 = _get_h2(hash);

    const size_t mask = hashmap->capacity - 1;
    const size_t idx = (size_t)(hash & (uint64_t)(mask));

    uint8_t out_h2 = 0xfe;

    if (_probe(hashmap, key, idx, target_h2, out_idx, &out_h2) == 0) {
        return 0;
    }

    if (out_h2 == ORANGE_HASHMAP_EMPTY || out_h2 == ORANGE_HASHMAP_DELETED) {
        return 1;
    }

    return -1;
}

int orange_hashmap_emplace(struct orange_hashmap * hashmap, const void * key, const void /* nullable */ * value, size_t * out_idx) {
    if (hashmap == NULL || key == NULL || out_idx == NULL || hashmap->capacity == 0 || hashmap->controls == NULL || hashmap->slots == NULL) {
        ERROR("Param is null!\n");
        return -1;
    }

    if (_check_rehash(hashmap) != 0) {
        ERROR("_check_rehash returned non 0 status code!\n");
        return -1;
    }

    const uint64_t hash = hashmap->hash(key);
    const uint8_t target_h2 = _get_h2(hash);

    const size_t mask = hashmap->capacity - 1;
    const size_t idx = (size_t)(hash & (uint64_t)(mask));

    uint8_t out_h2 = 0xfe;

    if (_probe(hashmap, key, idx, target_h2, out_idx, &out_h2) != 1) {
        return 1;
    }

    memcpy(orange_hashmap_get_index_key(hashmap, *out_idx, void), key, hashmap->key_size);
    if (value != NULL) {
        memcpy(orange_hashmap_get_index_value(hashmap, *out_idx, void), value, hashmap->value_size);
    }

    hashmap->controls[*out_idx] = target_h2;
    hashmap->size++;

    if (out_h2 == ORANGE_HASHMAP_DELETED) {
        hashmap->tombstones--;
    }

    return 0;
}

int orange_hashmap_remove(struct orange_hashmap * hashmap, const void * key) {
    if (hashmap == NULL || key == NULL || hashmap->capacity == 0 || hashmap->controls == NULL || hashmap->slots == NULL) {
        ERROR("Param is null!\n");
        return -1;
    }

    if (hashmap->size == 0) {
        ERROR("Size is 0!\n");
        return -1;
    }

    const uint64_t hash = hashmap->hash(key);
    const uint8_t target_h2 = _get_h2(hash);

    const size_t mask = hashmap->capacity - 1;
    const size_t idx = (size_t)(hash & (uint64_t)(mask));

    size_t out_idx = 0;
    uint8_t out_h2 = 0xfe;

    if (_probe(hashmap, key, idx, target_h2, &out_idx, &out_h2) != 0) {
        return 1;
    }

    sha256_explicit_bzero(orange_hashmap_get_index_key(hashmap, out_idx, void), hashmap->key_size + hashmap->value_size);

    hashmap->controls[out_idx] = ORANGE_HASHMAP_DELETED;
    hashmap->size--;
    hashmap->tombstones++;

    return 0;
}

int orange_hashmap_erase(struct orange_hashmap * hashmap) {
    if (hashmap == NULL || hashmap->capacity == 0 || hashmap->controls == NULL || hashmap->slots == NULL) {
        ERROR("Param is null!\n");
        return -1;
    }

    memset(hashmap->controls, ORANGE_HASHMAP_EMPTY, hashmap->capacity);
    sha256_explicit_bzero(hashmap->slots, hashmap->capacity * (hashmap->key_size + hashmap->value_size));

    hashmap->size = 0;
    hashmap->tombstones = 0;

    return 0;
}

int orange_hashmap_remove_index(struct orange_hashmap * hashmap, const size_t idx) {
    if (hashmap == NULL || hashmap->capacity == 0 || hashmap->controls == NULL || hashmap->slots == NULL) {
        ERROR("Param is null!\n");
        return -1;
    }

    sha256_explicit_bzero(orange_hashmap_get_index_key(hashmap, idx, void), hashmap->key_size + hashmap->value_size);

    hashmap->controls[idx] = ORANGE_HASHMAP_DELETED;
    hashmap->size--;
    hashmap->tombstones++;

    return 0;
}
