#include "kernel/drivers/vga_text.h"
#include "kernel/drivers/serial.h"
#include "kernel/interrupts.h"
#include "kernel/drivers/timer.h"
#include "kernel/utils/sleep.h"
#include "kernel/drivers/keyboard.h"
#include "memory/pmm.h"
#include "memory/vmm.h"
#include "memory/heap.h"


vga_text terminal;

void terminal_setup()
{
  vga_text_init(&terminal);
  serial_init();
  interrupts_init();
  timer_init(100);
  ps2_controller_init();
  ps2_keyboard_init();
 
  /* one boot banner on both outputs: the screen and COM1 */
  vga_text_writeline(&terminal, "Atobold 0.0.2");
  serial_write("Atobold 0.0.2\n");
  init_pmm();
  init_vmm();
  init_heap();

#ifdef CRASH_DEMO
  /* deliberate fault so the exception reporter can be seen and tested;
     'make test-panic' builds with this defined */
  __asm__ volatile ("ud2");
#endif
}

void kernel_main(void)
{
  terminal_setup();
  uint32_t * numbers = (uint32_t * ) kmalloc (5 * sizeof(uint32_t));
  for (int i = 0; i < 5; i++) {
    numbers[i] = (i + 1) * 10; // Stores 10, 20, 30, 40, 50
  }

  vga_text_write(&terminal, "Values: ");
  for (int i = 0; i < 5; i++) {
    vga_text_writedec(&terminal, numbers[i]);
    vga_text_write(&terminal, " ");
  }
  vga_text_writeline(&terminal, "");

  /* nothing to do yet; halt instead of spinning (the old busy loop
     pinned a host CPU core at 100% under QEMU) */
  for (;;) {
    __asm__ volatile ("hlt");
  }
}
