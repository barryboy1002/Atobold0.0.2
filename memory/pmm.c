#include "memory/pmm.h"
#include "kernel/drivers/vga_text.h"

extern vga_text terminal;

uint32_t * bitmap = (uint32_t *)BITMAP_BASE;
uint32_t total_frames = 0;
uint32_t bitmap_entries = 0; 

extern char _kernel_start;
extern char _kernel_end;

void bitmap_set_frame(uint32_t frame_index){
  uint32_t bitmap_index = frame_index/sizeof(uint32_t);
  uint32_t bit_index = frame_index % sizeof(uint32_t);

  bitmap[bitmap_index] |= (1U << bit_index);
}

void* alloc_frame(void){
  uint32_t frame_i;
  for(frame_i = 0; frame_i < total_frames; frame_i++){
    uint32_t is_reserved = (bitmap[frame_i/32] &(1U << (frame_i % 32)));
    if(!is_reserved){
      bitmap_set_frame(frame_i);
      return  (void *)(frame_i * FRAME_SIZE);
    }
  }
  return NULL;
}

void free_frame(void * frame_address){
  uint32_t frame_i = (uint32_t)frame_address/FRAME_SIZE;
  bitmap_clear_frame(frame_i);
}

void bitmap_clear_frame(uint32_t frame_index){
  uint32_t bitmap_index = frame_index/sizeof(uint32_t);
  uint32_t bit_index = frame_index % sizeof(uint32_t);

  bitmap[bitmap_index] &= ~(1U << bit_index);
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

  //find the max usable physical RAM address to calculate max frames
  for(uint16_t entry_no = 0 ; entry_no < map_entry_count; entry_no++){
    uint64_t highest_access = memory_map[entry_no].base + memory_map[entry_no].length;
    if(highest_access >  max_usable_address){
      max_usable_address = highest_access;
    }
  }

  //calculate bitmap dimensions
  total_frames = max_usable_address / FRAME_SIZE;
  bitmap_entries = (total_frames + 32 - 1) / 32;

  //set all entries to reserves for safety
  for(uint32_t bitmap_entry_no = 0; bitmap_entry_no < bitmap_entries ; bitmap_entry_no ++){
    bitmap[bitmap_entry_no] = 0xFFFFFFFF;
  }

  //mark usable regions free using  the bitmap
  for(uint32_t entry_no= 0; entry_no < map_entry_count; entry_no++){
    if(memory_map[entry_no].type == 1){//Usable RAM
      uint64_t starting_frame_index = (memory_map[entry_no].base / FRAME_SIZE);
      uint64_t frame_length  = memory_map[entry_no].length/FRAME_SIZE ;
      for(uint32_t bitmap_entry_no = starting_frame_index; bitmap_entry_no < starting_frame_index + frame_length;
        bitmap_entry_no++) bitmap_clear_frame(bitmap_entry_no);
    }
  }
  
  //protect kernel frames, bitmap and bootloader
  bitmap_set_frame(0);//protect bios data

  //kernel
  uint32_t kernel_frame_index = (uint32_t)&_kernel_start/ FRAME_SIZE;
  uint32_t kernel_frame_end = (uint32_t)(&_kernel_end + FRAME_SIZE - 1)/ FRAME_SIZE;

  for(;kernel_frame_index < kernel_frame_end; kernel_frame_index++){
    bitmap_set_frame(kernel_frame_index);
  }

  //bitmap
  uint32_t bitmap_frame_start = BITMAP_BASE/ FRAME_SIZE;
  uint32_t bitmap_size_bytes = bitmap_entries * sizeof(uint32_t);
  uint32_t bitmap_frame_count = (bitmap_size_bytes + FRAME_SIZE -1)/FRAME_SIZE;

  for(uint32_t entry_no = 0; entry_no < bitmap_frame_count;entry_no++){
    bitmap_set_frame(bitmap_frame_start + entry_no);
  }

  //protect the bootloader
  bitmap_set_frame(0x7C00/FRAME_SIZE);

  //protect video memory
  uint32_t video_frame_index = 0xA0000/FRAME_SIZE;
  uint32_t video_frame_end = 0xFFFFF/ FRAME_SIZE;
  for(;video_frame_index < video_frame_end; video_frame_index ++){
    bitmap_set_frame(video_frame_index);
  }

  //print_bitmap_summary();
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
    uint32_t state =  (bitmap[f/32] & (1 << (f % 32))) ? 1 : 0;

    if(state == 0) total_free_frames ++;
    else total_used_frames ++;

    if(state != current_state){
      vga_text_write(&terminal, current_state == 1 ? "[RSVD: 0x" : "[FREE: 0x");
      vga_text_writehex(&terminal, current_run_start);
      vga_text_write(&terminal, "-0x");
      vga_text_writehex(&terminal, ((f - 1) * 4096)+ 4095 );
      vga_text_write(&terminal,"]");

      current_state = state;
      current_run_start  = f;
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
