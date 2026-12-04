#include "memory/pmm.h"
#include "kernel/drivers/vga_text.h"
#include "kernel/drivers/serial.h"

extern vga_text terminal;

uint32_t * bitmap = (uint32_t *)BITMAP_BASE;
uint32_t total_frames = 0;
uint32_t bitmap_entries = 0; 

extern char _kernel_start;
extern char _kernel_end;

void bitmap_set_frame(uint32_t frame_index){
  if(frame_index >= total_frames) return;

  uint32_t bitmap_index = frame_index/32;
  uint32_t bit_index = frame_index % 32;

  bitmap[bitmap_index] |= (1U << bit_index);
}

void* alloc_frame(void){
  for(uint32_t frame_i = 256; frame_i < total_frames; frame_i++){
    uint32_t is_reserved = (bitmap[frame_i/32] &(1U << (frame_i % 32)));
    if(!is_reserved){
      bitmap_set_frame(frame_i);
      return  (void *)(frame_i * FRAME_SIZE);
    }
  }
  return NULL;
}

void free_frame(void * frame_address){
  uintptr_t address = (uintptr_t)frame_address;

  if(frame_address == NULL ||
     (address & (FRAME_SIZE - 1)) != 0 ||
     address < 0x100000) {
    return;
  }

  uint32_t frame_i = (uint32_t)(address / FRAME_SIZE);
  if(frame_i >= total_frames) return;

  bitmap_clear_frame(frame_i);
}

void bitmap_clear_frame(uint32_t frame_index){
  if(frame_index >= total_frames) return;

  uint32_t bitmap_index = frame_index/32;
  uint32_t bit_index = frame_index % 32;

  bitmap[bitmap_index] &= ~(1U << bit_index);
}

void protect_critical_segments(void){
  //protect kernel frames, bitmap and bootloader
  bitmap_set_frame(0);//protect bios data

  //kernel
  uintptr_t start = (uintptr_t)&_kernel_start;
  uintptr_t end  = (uintptr_t)&_kernel_end;
  uint32_t kernel_frame_index = (uint32_t)(start / FRAME_SIZE);
  uint32_t kernel_frame_end =
    (uint32_t)(end / FRAME_SIZE) +
    ((end % FRAME_SIZE) != 0);

  for(;kernel_frame_index < kernel_frame_end; kernel_frame_index++){
    if(kernel_frame_index >= total_frames) break;
    bitmap_set_frame(kernel_frame_index);
  }

  //bitmap
  uint32_t bitmap_frame_start = BITMAP_BASE/ FRAME_SIZE;
  uint32_t bitmap_size_bytes = bitmap_entries * sizeof(uint32_t);
  uint32_t bitmap_frame_count = (bitmap_size_bytes + FRAME_SIZE -1)/FRAME_SIZE;

  for(uint32_t entry_no = 0; entry_no < bitmap_frame_count;entry_no++){
    uint32_t frame = bitmap_frame_start + entry_no;
    if(frame >= total_frames) break;
    bitmap_set_frame(frame);
  }

  //protect the bootloader
  if(0x7C00 / FRAME_SIZE < total_frames){
    bitmap_set_frame(0x7C00/FRAME_SIZE);
  }

  //protect video memory
  uint32_t video_frame_index = 0xA0000/FRAME_SIZE;
  uint32_t video_frame_end = 0xFFFFF/ FRAME_SIZE;
  for(;video_frame_index <= video_frame_end; video_frame_index ++){
    bitmap_set_frame(video_frame_index);
  }
}

void init_pmm(void){
  uint16_t map_entry_count = *(uint16_t *)0x4FFC;
  memory_map_entry_t * memory_map = (memory_map_entry_t * ) 0x5000;
  vga_text_write(&terminal, "Entries: ");
  vga_text_writehex(&terminal, map_entry_count);
  vga_text_writeline(&terminal, "");
  for(uint16_t entry_no = 0; entry_no < map_entry_count; entry_no ++){
    //Format: #0: B:0x0000000000 L:0x0000000000 T:0x01
    vga_text_write(&terminal, "#");
    vga_text_writedec(&terminal, entry_no);

    vga_text_write(&terminal,"  B:" );
    vga_text_writehex(&terminal, memory_map[entry_no].base);

    vga_text_write(&terminal,"  L:");
    vga_text_writehex(&terminal, memory_map[entry_no].length);

    vga_text_write(&terminal,"  T:" );
    vga_text_writehex(&terminal, memory_map[entry_no].type);
    vga_text_writeline(&terminal, "");
  }

  uint64_t max_usable_address = 0;

  // Find the highest address reported as usable RAM.
  for(uint16_t entry_no = 0 ; entry_no < map_entry_count; entry_no++){
    if(memory_map[entry_no].type == 1){
      uint64_t highest_access =
        memory_map[entry_no].base + memory_map[entry_no].length;
      if(highest_access > max_usable_address){
        max_usable_address = highest_access;
      }
    }
  }

  //calculate bitmap dimensions
  total_frames = max_usable_address / FRAME_SIZE;
  bitmap_entries = (total_frames + 32 - 1) / 32;

  //set all entries to reserves for safety
  for(uint32_t bitmap_entry_no = 0; bitmap_entry_no < bitmap_entries ; bitmap_entry_no ++){
    bitmap[bitmap_entry_no] = 0xFFFFFFFF;
  }

  // Mark usable physical frames free.
  for(uint16_t entry_no = 0; entry_no < map_entry_count; entry_no++){
    if(memory_map[entry_no].type == 1){
      uint64_t region_start = memory_map[entry_no].base;
      uint64_t region_end =
        memory_map[entry_no].base + memory_map[entry_no].length;

      uint64_t start_address =
        (region_start + FRAME_SIZE - 1) &
        ~((uint64_t)FRAME_SIZE - 1);
      uint64_t end_address =
        region_end & ~((uint64_t)FRAME_SIZE - 1);

      uint64_t starting_frame = start_address / FRAME_SIZE;
      uint64_t end_frame = end_address / FRAME_SIZE;

      // Keep allocations out of the low-memory and bootstrap region.
      if(starting_frame < 256) starting_frame = 256;
      if(end_frame > total_frames) end_frame = total_frames;

      for(uint64_t frame = starting_frame; frame < end_frame; frame++){
        bitmap_clear_frame((uint32_t)frame);
      }
    }
  }
   protect_critical_segments();

  print_bitmap_summary();
}


void print_bitmap_summary(void){
  vga_text_writeline(&terminal, "BITMAP :");

  uint32_t total_free_frames = 0;
  uint32_t total_used_frames = 0;

  /*Get initial state of Frame 0: 1 = reserved, 0=free*/
  uint32_t current_state = (bitmap[0] & 1) ? 1 : 0;
  uint32_t current_run_start = 0;

  /*scan the entire bitmap for consecutive blocks*/
  for (uint32_t f = 0; f < total_frames; f++){
    uint32_t state =  (bitmap[f/32] & (1U << (f % 32))) ? 1 : 0;

    if(state == 0) total_free_frames ++;
    else total_used_frames ++;

    if(state != current_state){
      vga_text_write(&terminal, current_state == 1 ? "[RSVD: 0x" : "[FREE: 0x");
      vga_text_writehex(&terminal, current_run_start);
      vga_text_write(&terminal, "-0x");
      vga_text_writehex(&terminal, ((f - 1) * 4096)+ 4095 );
      vga_text_write(&terminal,"]");

      current_state = state;
      current_run_start  = f * FRAME_SIZE;
    }
  }

  /*Print the very last block of the loop*/  
  vga_text_write(&terminal, current_state == 1? "[RSVD: 0x" : "[FREE: 0x");
  vga_text_writehex(&terminal, current_run_start);
  vga_text_write(&terminal, "-0x");
  vga_text_writehex(&terminal, ((total_frames - 1) * 4096)+ 4095 );
  vga_text_write(&terminal,"]");

  /*Print one line summary*/
  vga_text_write(&terminal, "TOTALS -> FREE: ");
  vga_text_writedec(&terminal, total_free_frames);
  vga_text_write(&terminal,"frames ( ");
  vga_text_writedec(&terminal, (total_free_frames * 4)/1024);
  vga_text_write(&terminal, " MB ) | Reserved: ");
  vga_text_writedec(&terminal, total_used_frames);
  vga_text_writeline(&terminal, " frames.");
}
