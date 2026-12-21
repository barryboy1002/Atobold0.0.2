#ifndef VMM_H
#define VMM_H

#define PAGE_PRESENT (1<<0)
#define PAGE_WRITEABLE (1<<1)
#define PAGE_USER ( 1<<2)


#define PRESENT_FAULT (1 << 0)
#define WRITE_FAULT (1<<1)
#define USER_FAULT (1<<2)
#define RESERVED_FAULT (1<<3)
#define INSTRUCTION_FETCH_FAULT (1<<4)

#define PAGE_SIZE 4096

#include "kernel/interrupts.h"
#include <stdint.h>

typedef uint32_t page_directory_t[1024];
typedef uint32_t page_table_t[1024];

void init_vmm(void);

page_table_t * create_page_table( uint32_t directory_index,
                                uint32_t flags);

void map_page(uint32_t virtual_address,
              uint32_t physical_address,
              uint32_t flags);

void unmap_page(uint32_t virtual_address);
uintptr_t get_physical_address( uint32_t virtual_address);
void page_fault_handler(interrupt_frame *  registers);

extern void flush_tlb(void);
extern void flush_tlb_page(uint32_t virtual_address);

extern void set_cr3(uintptr_t dir_ptr);
extern void set_cr0();
extern uint32_t get_cr2();


#endif
