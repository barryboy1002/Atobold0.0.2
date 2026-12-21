#ifndef HEAP_H
#define HEAP_H

#define HEAP_START 0x00400000 //dir index 1

#include <stddef.h>
#include <stdbool.h>
#include <stdint.h>

typedef struct heap_header{
  size_t size;
  bool free;
  struct heap_header * next;
}heap_header_t;

void init_heap(void);
void  * kmalloc(size_t required_size);
void kfree(void * ptr);
void expand_heap(size_t required_size);

#endif
