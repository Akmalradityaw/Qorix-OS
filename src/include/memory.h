#ifndef MEMORY_H
#define MEMORY_H

void memory_init(unsigned int heap_size);
void* kmalloc(unsigned int size);
void kfree(void* ptr);
unsigned int memory_used(void);
unsigned int memory_total(void);

#endif
