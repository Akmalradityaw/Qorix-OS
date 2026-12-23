#include "serial.h"
#include "io.h"

#define COM1_PORT 0x3F8

/* shortcut: RX ring buffer 64 byte tanpa konsumen — serial_try_getchar tak dipanggil siapa pun, data masuk menumpuk lalu dibuang saat penuh; upgrade path: shell membaca serial_try_getchar (echo/serial console) */

static int serial_ready = 0;

static int is_transmit_empty(void) {
    return inb(COM1_PORT + 5) & 0x20;
}

int serial_init(void) {
    outb(COM1_PORT + 1, 0x00);    /* Nonaktifkan semua interrupt UART */
    outb(COM1_PORT + 3, 0x80);    /* Aktifkan DLAB (set baud rate divisor) */
    outb(COM1_PORT + 0, 0x03);    /* Divisor low byte: 3 (38400 baud) */
    outb(COM1_PORT + 1, 0x00);    /* Divisor high byte */
    outb(COM1_PORT + 3, 0x03);    /* 8 bit, no parity, 1 stop bit (8N1) */
    outb(COM1_PORT + 2, 0xC7);    /* Aktifkan FIFO, bersihkan, threshold 14 byte */
    outb(COM1_PORT + 4, 0x0B);    /* IRQs enabled, RTS/DSR set */

    /* Loopback test untuk memastikan chip UART merespons */
    outb(COM1_PORT + 4, 0x1E);    /* Set loopback mode */
    outb(COM1_PORT + 0, 0xAE);    /* Kirim byte uji */
    if (inb(COM1_PORT + 0) != 0xAE) {
        serial_ready = 0;
        return -1;
    }

    /* Kembali ke operasi normal */
    outb(COM1_PORT + 4, 0x0F);
    serial_ready = 1;
    return 0;
}

void serial_putchar(char c) {
    if (!serial_ready) return;
    if (c == '\n') {
        while (is_transmit_empty() == 0) {}
        outb(COM1_PORT, '\r');
    }
    while (is_transmit_empty() == 0) {}
    outb(COM1_PORT, (unsigned char)c);
}

void serial_print(const char* str) {
    if (!serial_ready) return;
    for (int i = 0; str[i] != '\0'; i++) {
        serial_putchar(str[i]);
    }
}

void serial_print_uint(unsigned int val) {
    if (!serial_ready) return;
    if (val == 0) {
        serial_putchar('0');
        return;
    }
    char buf[16];
    int i = 0;
    while (val > 0) {
        buf[i++] = '0' + (val % 10);
        val /= 10;
    }
    while (i > 0) {
        serial_putchar(buf[--i]);
    }
}

void serial_log(const char* tag, const char* msg) {
    serial_putchar('[');
    serial_print(tag);
    serial_print("] ");
    serial_print(msg);
    serial_putchar('\n');
}

#define SERIAL_RX_BUF_SIZE 64

static char rx_buf[SERIAL_RX_BUF_SIZE];
static unsigned int rx_head = 0;
static unsigned int rx_tail = 0;

static void rx_push(char c) {
    unsigned int next = (rx_head + 1) % SERIAL_RX_BUF_SIZE;
    if (next != rx_tail) {
        rx_buf[rx_head] = c;
        rx_head = next;
    }
}

void serial_irq_init(void) {
    outb(COM1_PORT + 1, 0x01); /* Enable Received Data Available interrupt (COM1) */
}

void serial_irq_handler(void) {
    while (inb(COM1_PORT + 5) & 0x01) { /* Data Ready */
        char c = (char)inb(COM1_PORT);
        rx_push(c);
    }
    outb(0x20, 0x20); /* EOI ke master PIC */
}

int serial_try_getchar(void) {
    if (rx_head == rx_tail) return -1;
    unsigned char c = (unsigned char)rx_buf[rx_tail];
    rx_tail = (rx_tail + 1) % SERIAL_RX_BUF_SIZE;
    return (int)c;
}
