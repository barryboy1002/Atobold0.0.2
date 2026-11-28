#ifndef KEYBOARD_H
#define KEYBOARD_H
#include <stdint.h>
void ps2_controller_init(void);
void ps2_keyboard_init(void);
void keyboard_handler(void);

#endif
