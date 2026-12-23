#include "task.h"
#include "memory.h"
#include "vga.h"
#include "tables.h"
#include "paging.h"

#define STACK_SIZE  4096
#define TIME_SLICE  2       /* Pindah task setiap 2 detak timer IRQ0 (100 Hz -> 20 ms) */

#define TASK_UNUSED 0
#define TASK_READY  1
#define TASK_DONE   2

struct task {
    int id;
    int state;
    char name[16];
    unsigned int esp;
    unsigned int* stack_base;
    unsigned int cr3;
    int pd_slot;        /* -1 untuk kernel task */
    unsigned int kstack_top; /* Atas stack kernel (TSS esp0) task ini */
    int waiting_input;  /* 1 bila task sedang menunggu karakter di SYS_GETCHAR */
};

static struct task tasks[MAX_TASKS];
static int current_task = 0;
static int scheduler_ready = 0;
static unsigned int slice_counter = 0;

static void copy_name(char* dst, const char* src) {
    int i = 0;
    while (i < 15 && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

void task_init(void) {
    for (int i = 0; i < MAX_TASKS; i++) {
        tasks[i].id = i;
        tasks[i].state = TASK_UNUSED;
        tasks[i].name[0] = '\0';
        tasks[i].esp = 0;
        tasks[i].stack_base = 0;
        tasks[i].cr3 = paging_get_kernel_dir();
        tasks[i].pd_slot = -1;
        tasks[i].kstack_top = 0;
        tasks[i].waiting_input = 0;
    }

    /* Task 0 adalah kernel shell utama — memakai stack TSS untuk transisi Ring 3 */
    tasks[0].state = TASK_READY;
    copy_name(tasks[0].name, "shell");
    tasks[0].kstack_top = tss_kernel_stack_top();
    current_task = 0;
    slice_counter = 0;
    scheduler_ready = 1;
}

int task_create(const char* name, void (*entry)(void)) {
    __asm__ volatile ("cli");

    int slot = -1;
    for (int i = 1; i < MAX_TASKS; i++) {
        if (tasks[i].state == TASK_UNUSED || tasks[i].state == TASK_DONE) {
            slot = i;
            break;
        }
    }
    if (slot < 0) {
        __asm__ volatile ("sti");
        return -1;
    }

    if (tasks[slot].stack_base) {
        kfree(tasks[slot].stack_base);
        tasks[slot].stack_base = 0;
    }

    unsigned int* stack = (unsigned int*)kmalloc(STACK_SIZE);
    if (!stack) {
        __asm__ volatile ("sti");
        return -2;
    }

    unsigned int* sp = (unsigned int*)((unsigned char*)stack + STACK_SIZE);

    /* Stack frame awal agar cocok dengan popa + iret di irq0_stub */
    *(--sp) = 0x202;                /* EFLAGS (bit IF = 1) */
    *(--sp) = 0x08;                 /* CS (kernel code segment) */
    *(--sp) = (unsigned int)entry;  /* EIP (entry point task) */
    *(--sp) = 0;                    /* eax */
    *(--sp) = 0;                    /* ecx */
    *(--sp) = 0;                    /* edx */
    *(--sp) = 0;                    /* ebx */
    *(--sp) = 0;                    /* esp (diabaikan popa) */
    *(--sp) = 0;                    /* ebp */
    *(--sp) = 0;                    /* esi */
    *(--sp) = 0;                    /* edi */
    /* Slot segmen yang dipop irq0_stub — urutan dari bawah: gs, fs, es, ds */
    *(--sp) = 0x10;                 /* ds */
    *(--sp) = 0x10;                 /* es */
    *(--sp) = 0x10;                 /* fs */
    *(--sp) = 0x10;                 /* gs */

    tasks[slot].state = TASK_READY;
    copy_name(tasks[slot].name, name);
    tasks[slot].esp = (unsigned int)sp;
    tasks[slot].stack_base = stack;
    tasks[slot].kstack_top = (unsigned int)((unsigned char*)stack + STACK_SIZE);
    tasks[slot].waiting_input = 0;

    __asm__ volatile ("sti");
    return slot;
}

unsigned int task_schedule(unsigned int current_esp) {
    if (!scheduler_ready) return current_esp;

    tasks[current_task].esp = current_esp;

    /* Task yang menunggu input tidak dipertahankan bila ada task lain siap —
     * langsung beri giliran (jangan tunggu slice habis) */
    slice_counter++;
    if (slice_counter < TIME_SLICE && tasks[current_task].state == TASK_READY
        && !tasks[current_task].waiting_input) {
        return current_esp;
    }
    slice_counter = 0;

    int prev = current_task;
    int next = prev;
    /* Utamakan task siap yang TIDAK sedang menunggu input */
    for (int i = 1; i <= MAX_TASKS; i++) {
        int idx = (prev + i) % MAX_TASKS;
        if (tasks[idx].state == TASK_READY && !tasks[idx].waiting_input) {
            next = idx;
            break;
        }
    }
    /* Semua task siap sedang menunggu: tetap di task sekarang agar poll berlanjut */

    /* Muat address space task terpilih bila berbeda dari CR3 aktif */
    unsigned int cr3_active;
    __asm__ volatile ("mov %%cr3, %0" : "=r"(cr3_active));
    if (tasks[next].cr3 != cr3_active) {
        paging_switch_directory(tasks[next].cr3);
    }
    /* Interrupt/syscall Ring 3 berikutnya dari task ini memakai stack kernelnya */
    tss_set_kernel_stack(tasks[next].kstack_top);

    current_task = next;
    return tasks[next].esp;
}

void task_yield(void) {
    /* Paksa scheduler jalan sekarang — hanya dari Ring 0 (gate IRQ DPL 0) */
    __asm__ volatile ("int $0x20");
}

/* shortcut: membangunkan semua penunggu sekaligus tanpa antrean — dua task
 * menunggu akan sama-sama bangun lalu berebut satu karakter;
 * upgrade path: wake per-task + antrian karakter per task */
void task_wake_input(void) {
    for (int i = 0; i < MAX_TASKS; i++) {
        if (tasks[i].state == TASK_READY && tasks[i].waiting_input) {
            tasks[i].waiting_input = 0;
        }
    }
}

void task_mark_waiting_input(int waiting) {
    tasks[current_task].waiting_input = waiting;
}

void task_set_current_cr3(unsigned int cr3) {
    tasks[current_task].cr3 = cr3;
}

void task_exit(void) {
    __asm__ volatile ("cli");
    tasks[current_task].state = TASK_DONE;
    __asm__ volatile ("sti");

    /* Tunggu IRQ0 berikutnya memindahkan eksekusi ke task lain */
    while (1) {
        __asm__ volatile ("hlt");
    }
}

void task_list(void) {
    for (int i = 0; i < MAX_TASKS; i++) {
        if (tasks[i].state == TASK_UNUSED) continue;
        vga_print("  [", COLOR_DEFAULT);
        vga_print_uint((unsigned int)tasks[i].id, COLOR_CYAN);
        vga_print("] ", COLOR_DEFAULT);
        vga_print(tasks[i].name, COLOR_DEFAULT);
        vga_print(" - ", COLOR_DEFAULT);
        if (tasks[i].state == TASK_READY) {
            vga_print("READY\n", COLOR_GREEN);
        } else {
            vga_print("DONE\n", COLOR_CYAN);
        }
    }
}

static volatile int demo_done = 0;

static void busy_delay(unsigned int tick_count) {
    unsigned int target = timer_get_ticks() + tick_count;
    while (timer_get_ticks() < target) {
        __asm__ volatile ("nop");
    }
}

static void worker_a(void) {
    for (int i = 1; i <= 3; i++) {
        vga_print("  [worker_a] preempt step ", COLOR_GREEN);
        vga_print_uint((unsigned int)i, COLOR_GREEN);
        vga_putchar('\n', COLOR_DEFAULT);
        busy_delay(12);
    }
    demo_done++;
    task_exit();
}

static void worker_b(void) {
    for (int i = 1; i <= 3; i++) {
        vga_print("  [worker_b] preempt step ", COLOR_CYAN);
        vga_print_uint((unsigned int)i, COLOR_CYAN);
        vga_putchar('\n', COLOR_DEFAULT);
        busy_delay(12);
    }
    demo_done++;
    task_exit();
}

void task_run_demo(void) {
    demo_done = 0;
    if (task_create("worker_a", worker_a) < 0 ||
        task_create("worker_b", worker_b) < 0) {
        vga_print("Gagal membuat task demo.\n", COLOR_DEFAULT);
        return;
    }

    while (demo_done < 2) {
        __asm__ volatile ("hlt");
    }
    vga_print("Semua worker preemptive selesai!\n", COLOR_DEFAULT);
}
