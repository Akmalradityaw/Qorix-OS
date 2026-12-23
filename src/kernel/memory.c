#include "memory.h"

extern unsigned int kernel_end;

struct mem_block {
    unsigned int size;
    int is_free;
    struct mem_block* next;
};

static struct mem_block* head = 0;
static unsigned int total_bytes = 0;

static unsigned int align8(unsigned int n) {
    return (n + 7u) & ~7u;
}

void memory_init(unsigned int heap_size) {
    unsigned int start = ((unsigned int)&kernel_end + 4095u) & ~4095u;
    total_bytes = heap_size;

    head = (struct mem_block*)start;
    head->size = heap_size - sizeof(struct mem_block);
    head->is_free = 1;
    head->next = 0;
}

void* kmalloc(unsigned int size) {
    if (size == 0 || !head) return 0;
    size = align8(size);

    struct mem_block* curr = head;
    while (curr) {
        if (curr->is_free && curr->size >= size) {
            if (curr->size >= size + sizeof(struct mem_block) + 8) {
                struct mem_block* next_blk =
                    (struct mem_block*)((unsigned char*)(curr + 1) + size);
                next_blk->size = curr->size - size - sizeof(struct mem_block);
                next_blk->is_free = 1;
                next_blk->next = curr->next;

                curr->size = size;
                curr->next = next_blk;
            }
            curr->is_free = 0;
            return (void*)(curr + 1);
        }
        curr = curr->next;
    }
    return 0;
}

void kfree(void* ptr) {
    if (!ptr) return;
    struct mem_block* blk = ((struct mem_block*)ptr) - 1;
    blk->is_free = 1;

    struct mem_block* curr = head;
    while (curr && curr->next) {
        if (curr->is_free && curr->next->is_free) {
            curr->size += sizeof(struct mem_block) + curr->next->size;
            curr->next = curr->next->next;
        } else {
            curr = curr->next;
        }
    }
}

unsigned int memory_used(void) {
    unsigned int used = 0;
    struct mem_block* curr = head;
    while (curr) {
        if (!curr->is_free) used += curr->size;
        curr = curr->next;
    }
    return used;
}

unsigned int memory_total(void) {
    return total_bytes;
}
