#include "tables.h"
#include "io.h"
#include "task.h"
#include "vga.h"
#include "serial.h"
#include "paging.h"
#include "syscall.h"

extern void gdt_flush(unsigned int);
extern void idt_flush(unsigned int);
extern void tss_flush(void);
extern void isr_default_stub(void);
extern void irq0_stub(void);
extern void irq1_stub(void);
extern void irq4_stub(void);
extern void isr_syscall_stub(void);
extern void isr_pf_stub(void);
extern void usermode_return(void);

extern void isr0(void);  extern void isr1(void);  extern void isr2(void);  extern void isr3(void);
extern void isr4(void);  extern void isr5(void);  extern void isr6(void);  extern void isr7(void);
extern void isr8(void);  extern void isr9(void);  extern void isr10(void); extern void isr11(void);
extern void isr12(void); extern void isr13(void); extern void isr15(void); extern void isr16(void);
extern void isr17(void); extern void isr18(void); extern void isr19(void); extern void isr20(void);
extern void isr21(void); extern void isr22(void); extern void isr23(void); extern void isr24(void);
extern void isr25(void); extern void isr26(void); extern void isr27(void); extern void isr28(void);
extern void isr29(void); extern void isr30(void); extern void isr31(void);

struct gdt_entry {
    unsigned short limit_low;
    unsigned short base_low;
    unsigned char  base_middle;
    unsigned char  access;
    unsigned char  granularity;
    unsigned char  base_high;
} __attribute__((packed));

struct gdt_ptr {
    unsigned short limit;
    unsigned int   base;
} __attribute__((packed));

struct idt_entry {
    unsigned short base_low;
    unsigned short selector;
    unsigned char  zero;
    unsigned char  flags;
    unsigned short base_high;
} __attribute__((packed));

struct idt_ptr {
    unsigned short limit;
    unsigned int   base;
} __attribute__((packed));

struct tss_entry {
    unsigned int prev_tss;
    unsigned int esp0;
    unsigned int ss0;
    unsigned int unused[23];
} __attribute__((packed));

static struct gdt_entry gdt[6];
static struct gdt_ptr   gp;
static struct idt_entry idt[256];
static struct idt_ptr   idtp;
static struct tss_entry tss;
static unsigned char    kernel_tss_stack[4096];

static volatile unsigned int ticks = 0;

static void gdt_set_gate(int num, unsigned int base, unsigned int limit,
                         unsigned char access, unsigned char gran) {
    gdt[num].base_low    = (base & 0xFFFF);
    gdt[num].base_middle = (base >> 16) & 0xFF;
    gdt[num].base_high   = (base >> 24) & 0xFF;
    gdt[num].limit_low   = (limit & 0xFFFF);
    gdt[num].granularity = ((limit >> 16) & 0x0F) | (gran & 0xF0);
    gdt[num].access      = access;
}

static void tss_init(void) {
    unsigned char* p = (unsigned char*)&tss;
    for (unsigned int i = 0; i < sizeof(tss); i++) p[i] = 0;

    tss.ss0  = 0x10;
    tss.esp0 = (unsigned int)(kernel_tss_stack + sizeof(kernel_tss_stack));

    unsigned int base  = (unsigned int)&tss;
    unsigned int limit = sizeof(tss) - 1;
    gdt_set_gate(5, base, limit, 0x89, 0x00);
}

void tss_set_kernel_stack(unsigned int esp0) {
    tss.esp0 = esp0;
}

unsigned int tss_kernel_stack_top(void) {
    return (unsigned int)(kernel_tss_stack + sizeof(kernel_tss_stack));
}

void gdt_init(void) {
    gp.limit = sizeof(gdt) - 1;
    gp.base  = (unsigned int)&gdt;
    gdt_set_gate(0, 0, 0, 0, 0);                // Null
    gdt_set_gate(1, 0, 0xFFFFFFFF, 0x9A, 0xCF); // Kernel code (0x08)
    gdt_set_gate(2, 0, 0xFFFFFFFF, 0x92, 0xCF); // Kernel data (0x10)
    gdt_set_gate(3, 0, 0xFFFFFFFF, 0xFA, 0xCF); // User code   (0x18 -> 0x1B)
    gdt_set_gate(4, 0, 0xFFFFFFFF, 0xF2, 0xCF); // User data   (0x20 -> 0x23)
    tss_init();
    gdt_flush((unsigned int)&gp);
    tss_flush();
}

static void idt_set_gate(unsigned char num, unsigned int base,
                         unsigned short sel, unsigned char flags) {
    idt[num].base_low  = base & 0xFFFF;
    idt[num].base_high = (base >> 16) & 0xFFFF;
    idt[num].selector  = sel;
    idt[num].zero      = 0;
    idt[num].flags     = flags;
}

#define PIT_COMMAND_PORT  0x43
#define PIT_CHANNEL0_PORT 0x40
#define PIT_BASE_FREQ     1193182u

static void pit_init(unsigned int hz) {
    if (hz == 0) hz = 100;
    unsigned int divisor = PIT_BASE_FREQ / hz;
    outb(PIT_COMMAND_PORT, 0x36);                        /* Channel 0, lobyte/hibyte, mode 3 (square wave) */
    outb(PIT_CHANNEL0_PORT, (unsigned char)(divisor & 0xFF));
    outb(PIT_CHANNEL0_PORT, (unsigned char)((divisor >> 8) & 0xFF));
}

static void pic_remap(void) {
    outb(0x20, 0x11); io_wait();
    outb(0xA0, 0x11); io_wait();
    outb(0x21, 0x20); io_wait(); // Master PIC -> vector 32..39
    outb(0xA1, 0x28); io_wait(); // Slave PIC  -> vector 40..47
    outb(0x21, 0x04); io_wait();
    outb(0xA1, 0x02); io_wait();
    outb(0x21, 0x01); io_wait();
    outb(0xA1, 0x01); io_wait();
    // Aktifkan IRQ0 (timer), IRQ1 (keyboard) dan IRQ4 (serial COM1)
    outb(0x21, 0xFC & ~(1 << 4));
    outb(0xA1, 0xFF);
}

unsigned int timer_irq_handler(unsigned int current_esp) {
    ticks++;
    outb(0x20, 0x20);              /* Kirim EOI dulu sebelum pindah stack */
    return task_schedule(current_esp);
}

unsigned int timer_get_ticks(void) {
    return ticks;
}

static void print_hex(unsigned int val, unsigned char color) {
    const char hex[] = "0123456789ABCDEF";
    char buf[11];
    buf[0] = '0';
    buf[1] = 'x';
    for (int i = 0; i < 8; i++) {
        buf[2 + i] = hex[(val >> ((7 - i) * 4)) & 0x0F];
    }
    buf[10] = '\0';
    vga_print(buf, color);
}

void page_fault_handler(unsigned int err_code) {
    unsigned int fault_addr;
    __asm__ volatile ("mov %%cr2, %0" : "=r"(fault_addr));

    int present  = err_code & 0x1;
    int write    = err_code & 0x2;
    int user     = err_code & 0x4;

    /* Pastikan page directory kembali ke kernel sebelum akses VGA / log */
    paging_switch_directory(paging_get_kernel_dir());

    serial_log("PF", "Page Fault tertangkap!");
    vga_print("\n[PAGE FAULT #PF] ", COLOR_CYAN);
    vga_print("Addr=", COLOR_DEFAULT);
    print_hex(fault_addr, COLOR_GREEN);
    vga_print(" Err=", COLOR_DEFAULT);
    print_hex(err_code, COLOR_GREEN);
    vga_print(" (", COLOR_DEFAULT);
    vga_print(user ? "Ring 3" : "Ring 0", COLOR_DEFAULT);
    vga_print(write ? ", Write" : ", Read", COLOR_DEFAULT);
    vga_print(present ? ", Protection" : ", Not-Present", COLOR_DEFAULT);
    vga_print(")\n", COLOR_DEFAULT);

    if (user) {
        vga_print("Proses Ring 3 dihentikan paksa oleh kernel.\n", COLOR_DEFAULT);
        syscall_set_exit_code(128 + 14);
        usermode_return();
    }

    /* Jika fault berasal dari kernel (Ring 0), hentikan CPU */
    vga_print("KERNEL PANIC: Page fault di Ring 0. System halted.\n", COLOR_CYAN);
    __asm__ volatile ("cli");
    while (1) {
        __asm__ volatile ("hlt");
    }
}

static const char* exception_names[32] = {
    "Divide-by-Zero (#DE)",      "Debug (#DB)",
    "Non-Maskable Int (NMI)",    "Breakpoint (#BP)",
    "Overflow (#OF)",            "Bound Range (#BR)",
    "Invalid Opcode (#UD)",      "Device Not Avail (#NM)",
    "Double Fault (#DF)",        "Coproc Segment Overrun",
    "Invalid TSS (#TS)",         "Segment Not Present (#NP)",
    "Stack-Segment Fault (#SS)", "General Protection (#GP)",
    "Page Fault (#PF)",          "Reserved",
    "x87 FPU Error (#MF)",       "Alignment Check (#AC)",
    "Machine Check (#MC)",       "SIMD Float (#XM)",
    "Virtualization (#VE)",      "Control Protection (#CP)",
    "Reserved", "Reserved", "Reserved", "Reserved",
    "Reserved", "Reserved", "Hypervisor Injection",
    "VMM Communication", "Security Exception", "Reserved"
};

/* shortcut: exception dari Ring 0 hanya panic berhenti — tanpa dump register/stack trace; upgrade path: simpan regs lengkap di isr_common_stub lalu cetak */
void exception_handler(unsigned int vector, unsigned int err_code, unsigned int cs) {
    int from_user = ((cs & 3u) == 3u);

    /* Pastikan page directory kembali ke kernel sebelum cetak/log */
    paging_switch_directory(paging_get_kernel_dir());

    serial_log("EXC", "CPU Exception tertangkap!");
    vga_print("\n[EXCEPTION] ", COLOR_CYAN);
    vga_print(vector < 32 ? exception_names[vector] : "Unknown", COLOR_DEFAULT);
    vga_print(" Vec=", COLOR_DEFAULT);
    vga_print_uint(vector, COLOR_GREEN);
    vga_print(" Err=", COLOR_DEFAULT);
    print_hex(err_code, COLOR_GREEN);
    vga_print(" CS=", COLOR_DEFAULT);
    print_hex(cs, COLOR_GREEN);
    vga_print(from_user ? " (Ring 3)\n" : " (Ring 0)\n", COLOR_DEFAULT);

    if (from_user && vector != 8 && vector != 18) {
        syscall_set_exit_code(128 + (int)vector);
        vga_print("Proses Ring 3 dihentikan paksa oleh kernel.\n", COLOR_DEFAULT);
        usermode_return();
    }

    vga_print("KERNEL PANIC: Fatal exception di Ring 0. System halted.\n", COLOR_CYAN);
    __asm__ volatile ("cli");
    while (1) {
        __asm__ volatile ("hlt");
    }
}

void idt_init(void) {
    idtp.limit = sizeof(idt) - 1;
    idtp.base  = (unsigned int)&idt;

    unsigned int isr_table[32] = {
        (unsigned int)isr0,  (unsigned int)isr1,  (unsigned int)isr2,  (unsigned int)isr3,
        (unsigned int)isr4,  (unsigned int)isr5,  (unsigned int)isr6,  (unsigned int)isr7,
        (unsigned int)isr8,  (unsigned int)isr9,  (unsigned int)isr10, (unsigned int)isr11,
        (unsigned int)isr12, (unsigned int)isr13, (unsigned int)isr_pf_stub, (unsigned int)isr15,
        (unsigned int)isr16, (unsigned int)isr17, (unsigned int)isr18, (unsigned int)isr19,
        (unsigned int)isr20, (unsigned int)isr21, (unsigned int)isr22, (unsigned int)isr23,
        (unsigned int)isr24, (unsigned int)isr25, (unsigned int)isr26, (unsigned int)isr27,
        (unsigned int)isr28, (unsigned int)isr29, (unsigned int)isr30, (unsigned int)isr31
    };

    for (int i = 0; i < 32; i++) {
        idt_set_gate((unsigned char)i, isr_table[i], 0x08, 0x8E);
    }

    idt_set_gate(14, (unsigned int)isr_pf_stub, 0x08, 0x8E);

    pic_remap();
    idt_set_gate(32,   (unsigned int)irq0_stub,        0x08, 0x8E);
    idt_set_gate(33,   (unsigned int)irq1_stub,        0x08, 0x8E);
    idt_set_gate(36,   (unsigned int)irq4_stub,        0x08, 0x8E);
    idt_set_gate(0x80, (unsigned int)isr_syscall_stub, 0x08, 0xEE); // DPL=3

    pit_init(100); /* 100 Hz: 10 ms per tick, sebelum sti */
    idt_flush((unsigned int)&idtp);
    __asm__ volatile ("sti");
}
