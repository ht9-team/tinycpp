#include "tcppmem.h"
#include <stdlib.h>
#include <string.h>

struct Block {
    Block *next;
    size_t used, capacity;
};

void *Arena::alloc(size_t bytes) {
    if (bytes > SIZE_MAX - sizeof(Block) - 7)
        return nullptr;
    bytes = (bytes + 7) & ~(size_t)7;
    if (!head || bytes > head->capacity - head->used) {
        size_t capacity = bytes < 4096 ? 4096 : bytes;
        Block *block = (Block *)calloc(1, sizeof(Block) + capacity);
        if (!block)
            return nullptr;
        block->next = head;
        block->capacity = capacity;
        head = block;
    }
    unsigned char *result = (unsigned char *)(head + 1) + head->used;
    head->used += bytes;
    return result;
}

void Arena::absorb(Arena *source) {
    if (!source->head || source == this) return;
    Block *last = source->head;
    while (last->next) last = last->next;
    last->next = head;
    head = source->head;
    source->head = nullptr;
}

Arena::~Arena() {
    clear();
}

void Arena::clear() {
    while (head) {
        Block *next = head->next;
        free(head);
        head = next;
    }
}

ObjectImage::~ObjectImage() {
    free(data);
}

bool ObjectImage::resize(size_t length) {
    // Keep all section offsets representable by the signed rel32 backend.
    if (length > INT32_MAX)
        return false;
    if (length > capacity) {
        size_t cap = capacity ? capacity : 64;
        while (cap < length)
            cap *= 2;
        void *p = realloc(data, cap);
        if (!p)
            return false;
        data = (unsigned char *)p;
        capacity = cap;
    }
    if (length > size)
        memset(data + size, 0, length - size);
    size = length;
    return true;
}
