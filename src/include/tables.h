#ifndef TABLES_H
#define TABLES_H

void gdt_init(void);
void idt_init(void);
unsigned int timer_get_ticks(void);
void tss_set_kernel_stack(unsigned int esp0);
unsigned int tss_kernel_stack_top(void);

#endif
