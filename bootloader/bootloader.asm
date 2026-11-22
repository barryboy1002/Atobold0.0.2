start:
  xor ax, ax
  mov ss, ax
  mov sp, 0x7C00
  mov ax, 07C0h
  mov ds, ax
  mov [boot_drive], dl ;hand over the boot drive identifier incase of dl is overridden
  cld ;lodsb in print_string must scan forward; some BIOSes leave the direction flag set

  mov si, title_string
  call print_string

  mov si, message_string
  call print_string



check_hdd_support:
  mov ah , 41h
  mov bx, 0x55AA ;magic number handshake
  mov dl, [boot_drive]
  int 13h

  jc kernel_load_error
  cmp bx , 0xAA55 
  jne kernel_load_error

  test cx, 1
  jz kernel_load_error

  call store_memory_map

  call load_kernel_from_disk
  jmp 0900h:0000;gives control to the kernel by jumping to its starting point.

store_memory_map:
  xor ax, ax
  mov ds, ax; in order to get exact addresses not relative
  
  xor ebx, ebx; clear ebx in first call to store continuation token 
  xor bp, bp ; used as a counter to store number of memory map entries 
  
  mov di , memory_map_buffer; safe memory location to write my memory map to
next_entry:
  xor ax , ax 
  mov es, ax

  mov eax, 0xE820
  mov edx, 0x534D4150; signature that indicates we are requesting for E820 memory map service
  mov ecx , 24 ; tell the bios I expect 24 bytes
  mov dword[es:di + 20], 1

  int 15h

  jc done ;jump if  there was an error
  
  cmp eax, 0x534D4150
  jne done

  add di, 24
  inc bp

  test ebx,ebx
  jnz next_entry

done:
  mov [memory_map_entries], bp
  mov ax, 07C0h
  mov ds, ax
  ret

load_kernel_from_disk:
  mov di, 3   ; read attempts remaining — transient read failures are normal

.read:
  mov ah, 42h ; service number , BIOS read sector function
  mov dl , [boot_drive] 
  mov si , dap ; point to the disk Access packet
  push di
  int 13h
  pop di

  ;INT 13h clears the carry flag on success  and  sets its  on error.
  jnc .done

  dec di
  jz kernel_load_error
  xor ah, ah  ; BIOS: reset the disk system, then try the read again
  mov dl, [boot_drive]
  int 13h
  jmp .read

.done:
  ret

kernel_load_error:
  mov si, load_error_string
  call print_string

  jmp $

print_string:
    mov ah, 0Eh ; bios number 0Eh, sets for teletype output function

print_char:
    lodsb ; loads byte at SI into AL and increments SI

    cmp al, 0 ; 0 stored in al if at end of string
    je printing_finished

    int 10h ;bios interrupt 0x10, to print char stored in AL
    jmp print_char

printing_finished:
  ;print new line 
  mov al , 10d; ASCII code for new line
  int 10h 

  ;read current  cursor position 
  mov ah, 03h ; function to read current cursor position
  mov bh ,0 ;page number for default page
  int 10h ; now used to read  cursor postion 

  ;move cursor to beginning 
  mov ah, 02h ; fucntion to set cursor position
  mov dl, 0 ; column  number(0  for beginning of line)
  int 10h ;0x10 to set cursor pos 

  ret 

title_string db "Welcome to the Atobold 0.0.2 Bootloader.....", 0
message_string db "Loading up the kernel for you......", 0
load_error_string db "Oh , oh there was a problem loading  the kernel", 0

memory_map_entries equ 0x4FFC
memory_map_buffer equ 0x5000
dap:
  db 0x10  ;size of the byte
  db 0  ;always reserved
  dw 56 ;number of sectors to read
  dw 0x0000 ; target memory offset
  dw 0x0900 ; target memory segment 
  dq 1  ;starting LBA
boot_drive db 0

times 510-($-$$) db 0 ; pads the rest of the bootloader with 510 bytes , aiming  for a 512-byte bootloader
dw 0xAA55 ; specifies the end of a bootloader, recognised by the bootloader
