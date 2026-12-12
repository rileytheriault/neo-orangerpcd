//
// Created by Riley J. Theriault (she/her) on 10/27/26.
// Email: rileyjtheriault@gmail.com
//

#ifndef ORANGERPCD_HASHMAP_H
#define ORANGERPCD_HASHMAP_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

struct orange_hashmap {
    uint8_t * controls;
    void * slots;

    size_t size;
    size_t capacity;
    size_t tombstones;

    size_t key_size;
    size_t value_size;

    bool     (*equ)(const void * left, const void * right);
    uint64_t (*hash)(const void * key);
};

#define ORANGE_HASHMAP_RESIZE_FACTOR 2
#define ORANGE_HASHMAP_STARTING_SIZE 32

#define ORANGE_HASHMAP_EMPTY 0x80
#define ORANGE_HASHMAP_DELETED 0xff

uint64_t noncryptographic_hash(const void * ptr, size_t size);

int orange_hashmap_new(struct orange_hashmap ** self, size_t key_size, size_t value_size, bool (*equ)(const void *, const void *), uint64_t (*hash)(const void *));
int orange_hashmap_delete(struct orange_hashmap ** self);

int orange_hashmap_init(struct orange_hashmap * hashmap, size_t key_size, size_t value_size, bool (*equ)(const void *, const void *), uint64_t (*hash)(const void *));
int orange_hashmap_free(struct orange_hashmap * hashmap);

int orange_hashmap_resize(struct orange_hashmap * hashmap, size_t new_capacity);

int orange_hashmap_find(const struct orange_hashmap * hashmap, const void * key, size_t * out_idx);
int orange_hashmap_emplace(struct orange_hashmap * hashmap, const void * key, const void /* nullable */ * value, size_t * out_idx);
int orange_hashmap_remove(struct orange_hashmap * hashmap, const void * key);
int orange_hashmap_erase(struct orange_hashmap * hashmap);

int orange_hashmap_remove_index(struct orange_hashmap * hashmap, size_t idx);

#define orange_hashmap_get_index_key(hashmap, index, key_type) (key_type *)((uint8_t *)((hashmap)->slots) + ((index) * ((hashmap)->key_size + (hashmap)->value_size)))
#define orange_hashmap_get_index_value(hashmap, index, value_type) (value_type *)((uint8_t *)((hashmap)->slots) + ((index) * ((hashmap)->key_size + (hashmap)->value_size)) + (hashmap)->key_size)

#define orange_hashmap_for_each_not_empty(hashmap) \
    for (size_t i = 0; i < (hashmap)->capacity; ++i) \
        if ((hashmap)->controls[i] < ORANGE_HASHMAP_EMPTY)

#endif //ORANGERPCD_HASHMAP_H