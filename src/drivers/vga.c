#include "vga.h"
#include "io.h"

#define VGA_ADDRESS 0xB8000
#define VGA_COLS 80
#define VGA_ROWS 25

static volatile unsigned short* const VGA = (unsigned short*)VGA_ADDRESS;
static int cursor_row = 0;
static int cursor_col = 0;

static void update_cursor(void) {
    unsigned short pos = cursor_row * VGA_COLS + cursor_col;
    outb(0x3D4, 0x0F);
    outb(0x3D5, (unsigned char)(pos & 0xFF));
    outb(0x3D4, 0x0E);
    outb(0x3D5, (unsigned char)((pos >> 8) & 0xFF));
}

static void scroll_if_needed(void) {
    if (cursor_row < VGA_ROWS) return;
    for (int r = 1; r < VGA_ROWS; r++) {
        for (int c = 0; c < VGA_COLS; c++) {
            VGA[(r - 1) * VGA_COLS + c] = VGA[r * VGA_COLS + c];
        }
    }
    unsigned short blank = (unsigned short)' ' | ((unsigned short)COLOR_DEFAULT << 8);
    for (int c = 0; c < VGA_COLS; c++) {
        VGA[(VGA_ROWS - 1) * VGA_COLS + c] = blank;
    }
    cursor_row = VGA_ROWS - 1;
}

void vga_clear(void) {
    unsigned short blank = (unsigned short)' ' | ((unsigned short)COLOR_DEFAULT << 8);
    for (int i = 0; i < VGA_COLS * VGA_ROWS; i++) VGA[i] = blank;
    cursor_row = 0;
    cursor_col = 0;
    update_cursor();
}

void vga_putchar(char ch, unsigned char color) {
    if (ch == '\n') {
        cursor_col = 0;
        cursor_row++;
        scroll_if_needed();
        update_cursor();
        return;
    }
    if (ch == '\b') {
        if (cursor_col > 0) {
            cursor_col--;
        } else if (cursor_row > 0) {
            cursor_row--;
            cursor_col = VGA_COLS - 1;
        }
        VGA[cursor_row * VGA_COLS + cursor_col] =
            (unsigned short)' ' | ((unsigned short)COLOR_DEFAULT << 8);
        update_cursor();
        return;
    }
    VGA[cursor_row * VGA_COLS + cursor_col] =
        (unsigned short)ch | ((unsigned short)color << 8);
    cursor_col++;
    if (cursor_col >= VGA_COLS) {
        cursor_col = 0;
        cursor_row++;
        scroll_if_needed();
    }
    update_cursor();
}

void vga_print(const char* str, unsigned char color) {
    for (int i = 0; str[i] != '\0'; i++) vga_putchar(str[i], color);
}

void vga_print_uint(unsigned int val, unsigned char color) {
    if (val == 0) {
        vga_putchar('0', color);
        return;
    }
    char buf[16];
    int i = 0;
    while (val > 0) {
        buf[i++] = '0' + (val % 10);
        val /= 10;
    }
    while (i > 0) vga_putchar(buf[--i], color);
}
