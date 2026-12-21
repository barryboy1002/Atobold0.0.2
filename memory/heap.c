#include "memory/heap.h"
#include "memory/vmm.h"
#include "memory/pmm.h"

heap_header_t * heap_start_head;
uintptr_t heap_end;

static heap_header_t * find_free_block(size_t requested_size)
{
  heap_header_t * current_head = heap_start_head;
  while(current_head){
    if(current_head->free && current_head->size >= requested_size){
      return current_head;
    }
    current_head =  current_head->next;
  }
  return NULL;
}

static void split_block(heap_header_t * block,size_t requested_size)
{
  size_t space_remaining  = (block->size - requested_size);
  if(space_remaining < sizeof(heap_header_t) + sizeof(uint8_t)){
    return; //to small to make a block
  }

  uintptr_t origin_block_end = (uintptr_t)(block) + block->size+ sizeof(heap_header_t);
  uintptr_t new_block_start = (uintptr_t)(block) + requested_size + sizeof(heap_header_t);
  heap_header_t *  new_block = (heap_header_t * )(new_block_start);

  new_block->size = origin_block_end - new_block_start - sizeof(heap_header_t);
  new_block->free = true;

  heap_header_t * temp_next = block->next;
  new_block->next  = temp_next;
  block->next = new_block;
  block->size = requested_size;
}

static void merge_blocks(heap_header_t * block)
{
  if(!block->next || !block->next->free)return;
  heap_header_t * block_to_merge = block->next;
  block->size += block_to_merge->size + sizeof(heap_header_t);
  block->next = block_to_merge->next;
  return merge_blocks(block);
}

static heap_header_t * get_header(void * ptr)
{
  return (heap_header_t *)((uintptr_t)ptr-sizeof(heap_header_t));
}



//TODO: : make sure I zero all allocated frames 
void init_heap()
{
  void  * physical_heap_start = alloc_frame();
  map_page(HEAP_START,(uintptr_t)physical_heap_start, PAGE_PRESENT|PAGE_WRITEABLE);

  heap_header_t *  first_header = (heap_header_t *)HEAP_START;
  first_header->size  = PAGE_SIZE - sizeof(heap_header_t );
  first_header->free = true;
  first_header->next = NULL;

  heap_start_head = first_header;
  heap_end = HEAP_START + 0x1000;

}

void expand_heap(size_t requested_size)
{
  size_t required_pages = (requested_size + PAGE_SIZE - 1) / PAGE_SIZE;
  for(size_t required_page = 0; required_page <  required_pages; required_page++){
    void * new_page_physical_start = alloc_frame();
    map_page(heap_end, (uintptr_t)new_page_physical_start, PAGE_PRESENT|PAGE_WRITEABLE);

    heap_header_t * traversal_head = heap_start_head;
    while(traversal_head){
      if(!traversal_head->next && !traversal_head->free){
        heap_header_t * new_frame_header = (heap_header_t *)heap_end;

        new_frame_header->free = true;
        new_frame_header->size = PAGE_SIZE - sizeof(heap_header_t);
        new_frame_header->next = NULL;

        traversal_head->next = new_frame_header;
        break;
      }else if (!traversal_head->next && traversal_head->free){
        traversal_head->size += PAGE_SIZE;
        break;
      }
        traversal_head = traversal_head->next;
    }
    heap_end += PAGE_SIZE;
  }
}

void * kmalloc(size_t requested_size)
{
  if(!requested_size)return NULL;
  heap_header_t * block = find_free_block(requested_size);

  if(block){
    split_block(block, requested_size);
    block->free = false;
    return (void * )((uintptr_t)block + sizeof(heap_header_t  ));
  }else{
    expand_heap(requested_size);
    return kmalloc(requested_size);
  }
}

void kfree(void * ptr)
{
  if(!ptr) return;
  heap_header_t * block_to_free = get_header(ptr);
  block_to_free->free=true;
  merge_blocks(block_to_free);
}
