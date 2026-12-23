#ifndef VGA_H
#define VGA_H

#define COLOR_DEFAULT 0x0F
#define COLOR_GREEN   0x0A
#define COLOR_CYAN    0x0B

void vga_clear(void);
void vga_putchar(char ch, unsigned char color);
void vga_print(const char* str, unsigned char color);
void vga_print_uint(unsigned int val, unsigned char color);

#endif
