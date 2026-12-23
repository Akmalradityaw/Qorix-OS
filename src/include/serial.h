#ifndef SERIAL_H
#define SERIAL_H

int serial_init(void);
void serial_putchar(char c);
void serial_print(const char* str);
void serial_print_uint(unsigned int val);
void serial_log(const char* tag, const char* msg);
void serial_irq_init(void);
void serial_irq_handler(void);
int serial_try_getchar(void);

#endif
