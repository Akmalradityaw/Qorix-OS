#include "syscall.h"
#include "vga.h"
#include "tables.h"
#include "keyboard.h"
#include "fs.h"
#include "paging.h"
#include "task.h"

extern void enter_usermode(unsigned int entry, unsigned int user_stack_top);
extern void usermode_return(void);

unsigned int kernel_return_esp = 0;
static int last_exit_code = 0;

void syscall_set_exit_code(int code) {
    last_exit_code = code;
}

int syscall_get_exit_code(void) {
    return last_exit_code;
}

/* Argumen string untuk exec berikutnya (diisi shell, dibaca Ring 3 via SYS_GETARGS) */
static char exec_args_buf[QRX_ARG_MAX];

void syscall_set_exec_args(const char* args) {
    int i = 0;
    if (args) {
        while (args[i] && i < QRX_ARG_MAX - 1) {
            exec_args_buf[i] = args[i];
            i++;
        }
    }
    exec_args_buf[i] = '\0';
}

static unsigned char user_stack[4096] __attribute__((aligned(4096)));

#define USER_LOAD_ADDR  0x00400000u /* 4 MB, sudah di-map PAGE_USER */
#define USER_MAX_SIZE   4096 /* Dibatasi 1 halaman kode user (0x400000) yang di-grant PAGE_USER — bukan FS_MAX_DATA yang kini 16 KB */

/* statis: stack kernel TSS hanya 4 KB, array 4 KB tak muat di frame */
static unsigned char data_buf[FS_MAX_DATA];

static int is_in_range(unsigned int addr, unsigned int len,
                       unsigned int start, unsigned int size) {
    if (addr < start) return 0;
    unsigned int offset = addr - start;
    if (offset > size) return 0;
    return len <= (size - offset);
}

static int is_valid_user_ptr(unsigned int ptr, unsigned int len) {
    if (ptr == 0) return 0;
    unsigned int stack_base = (unsigned int)user_stack;
    unsigned int stack_size = (unsigned int)sizeof(user_stack);

    return is_in_range(ptr, len, USER_LOAD_ADDR, USER_MAX_SIZE) ||
           is_in_range(ptr, len, stack_base, stack_size);
}

static int copy_user_cstr(char* dst, unsigned int src_ptr, unsigned int max_len) {
    if (max_len == 0) return -1;
    for (unsigned int i = 0; i < max_len; i++) {
        if (!is_valid_user_ptr(src_ptr + i, 1)) return -1;
        char c = *((const char*)(src_ptr + i));
        dst[i] = c;
        if (c == '\0') return (int)i;
    }
    dst[max_len - 1] = '\0';
    return -2; /* Tidak menemukan null-terminator dalam batas max_len */
}

static int is_protected_file(const char* name) {
    return (fs_get_flags(name) & FS_FLAG_SYSTEM) != 0;
}

unsigned int syscall_handler(unsigned int num, unsigned int a1,
                             unsigned int a2, unsigned int a3) {
    char name_buf[FS_MAX_NAME];

    switch (num) {
        case SYS_WRITE: {
            char msg_buf[256];
            if (copy_user_cstr(msg_buf, a1, sizeof(msg_buf)) < 0) {
                return (unsigned int)-1;
            }
            vga_print(msg_buf, COLOR_GREEN);
            return 0;
        }

        case SYS_TICKS:
            return timer_get_ticks();

        case SYS_EXIT:
            last_exit_code = (int)a1;
            usermode_return();
            return 0;

        /* shortcut: Ctrl+C hanya bekerja saat program memanggil SYS_GETCHAR — program busy-loop tanpa syscall tak bisa dibatalkan; upgrade path: flag sinyal dicek timer IRQ0 / kill per task */
        case SYS_GETCHAR: {
            for (;;) {
                int c = keyboard_try_getchar();
                if (c >= 0) {
                    if (c == 0x03) {
                        vga_print("^C\n", COLOR_CYAN);
                        last_exit_code = 130; /* 128 + SIGINT (2) */
                        usermode_return();
                        return 0;
                    }
                    return (unsigned int)c;
                }
                task_mark_waiting_input(1);
                __asm__ volatile ("sti; hlt; cli");
                task_mark_waiting_input(0);
            }
        }

        case SYS_TRY_GETCHAR: {
            int c = keyboard_try_getchar();
            if (c == 0x03) {
                vga_print("^C\n", COLOR_CYAN);
                last_exit_code = 130;
                usermode_return();
                return 0;
            }
            return (unsigned int)c; /* -1 (0xFFFFFFFF) bila kosong */
        }

        case SYS_CLEAR:
            vga_clear();
            return 0;

        case SYS_READ: {
            unsigned int max_size = a3;
            if (max_size == 0 || !is_valid_user_ptr(a2, max_size)) {
                return (unsigned int)-1;
            }
            if (copy_user_cstr(name_buf, a1, sizeof(name_buf)) <= 0) {
                return (unsigned int)-1;
            }
            int n = fs_read_bin(name_buf, (unsigned char*)a2, max_size);
            if (n >= 0 && (unsigned int)n < max_size) {
                ((unsigned char*)a2)[n] = '\0';
            }
            return (unsigned int)n;
        }

        case SYS_PUTCHAR:
            vga_putchar((char)a1, COLOR_DEFAULT);
            return 0;

        case SYS_WRITE_FILE: {
            unsigned int size = a3;
            if (size > FS_MAX_DATA) return (unsigned int)-1;
            if (size > 0 && !is_valid_user_ptr(a2, size)) {
                return (unsigned int)-1;
            }
            if (copy_user_cstr(name_buf, a1, sizeof(name_buf)) <= 0) {
                return (unsigned int)-1;
            }
            if (is_protected_file(name_buf)) {
                return (unsigned int)-2; /* Ditolak: file sistem terproteksi */
            }
            if (size > 0) {
                const unsigned char* src = (const unsigned char*)a2;
                for (unsigned int i = 0; i < size; i++) {
                    data_buf[i] = src[i];
                }
            }
            return (unsigned int)fs_write_bin(name_buf, data_buf, size);
        }

        case SYS_RM_FILE: {
            if (copy_user_cstr(name_buf, a1, sizeof(name_buf)) <= 0) {
                return (unsigned int)-1;
            }
            if (is_protected_file(name_buf)) {
                return (unsigned int)-2; /* Ditolak: file sistem terproteksi */
            }
            return (unsigned int)fs_rm(name_buf);
        }

        case SYS_LIST_FILES:
            fs_list();
            return 0;

        case SYS_GETARGS: {
            /* shortcut: argumen hanya satu string datar tanpa argv/argc —
             * program harus mem-parse sendiri; upgrade path: layout argv di user stack */
            char* dst = (char*)a1;
            unsigned int max_len = a2;
            if (max_len == 0 || !is_valid_user_ptr((unsigned int)dst, max_len)) {
                return (unsigned int)-1;
            }
            unsigned int i = 0;
            while (exec_args_buf[i] && i + 1 < max_len) {
                dst[i] = exec_args_buf[i];
                i++;
            }
            dst[i] = '\0';
            return i;
        }

        default:
            return (unsigned int)-1;
    }
}

/* Demo Ring 3 kini menjalankan hello.bin dari DiskFS lewat syscall_exec_file —
 * tidak ada lagi kode mesin user yang di-hardcode di kernel (v1.8.0) */
void syscall_run_usermode_demo(void) {
    syscall_set_exec_args("");
    syscall_exec_file("hello.bin");
}

/* shortcut: header QRX1 tanpa relocasi (biner tetap hanya muat di satu alamat 0x400000)
 * dan shell masih terblokir selama program berjalan; upgrade path: tabel relocasi + eksekusi sebagai task scheduler */

extern unsigned char hello_bin_start[];
extern unsigned char hello_bin_end[];
extern unsigned char app_bin_start[];
extern unsigned char app_bin_end[];
extern unsigned char note_bin_start[];
extern unsigned char note_bin_end[];
extern unsigned char fault_bin_start[];
extern unsigned char fault_bin_end[];
extern unsigned char calc_bin_start[];
extern unsigned char calc_bin_end[];

void syscall_install_demo_bin(void) {
    unsigned int hello_size = (unsigned int)(hello_bin_end - hello_bin_start);
    fs_write_bin("hello.bin", hello_bin_start, hello_size);
    fs_set_flags("hello.bin", FS_FLAG_SYSTEM);

    unsigned int app_size = (unsigned int)(app_bin_end - app_bin_start);
    fs_write_bin("app.bin", app_bin_start, app_size);
    fs_set_flags("app.bin", FS_FLAG_SYSTEM);

    unsigned int note_size = (unsigned int)(note_bin_end - note_bin_start);
    fs_write_bin("note.bin", note_bin_start, note_size);
    fs_set_flags("note.bin", FS_FLAG_SYSTEM);

    unsigned int fault_size = (unsigned int)(fault_bin_end - fault_bin_start);
    fs_write_bin("fault.bin", fault_bin_start, fault_size);
    fs_set_flags("fault.bin", FS_FLAG_SYSTEM);

    unsigned int calc_size = (unsigned int)(calc_bin_end - calc_bin_start);
    fs_write_bin("calc.bin", calc_bin_start, calc_size);
    fs_set_flags("calc.bin", FS_FLAG_SYSTEM);
}

int syscall_exec_file(const char* name) {
    unsigned char* dst = (unsigned char*)USER_LOAD_ADDR;
    int bytes = fs_read_bin(name, dst, USER_MAX_SIZE);
    if (bytes <= 0) return -1;

    /* Header QRX1 opsional — biner flat lama tanpa magic tetap jalan dari USER_LOAD_ADDR */
    unsigned int entry_addr = USER_LOAD_ADDR;
    if (bytes >= (int)sizeof(struct qrx_header)) {
        struct qrx_header* hdr = (struct qrx_header*)USER_LOAD_ADDR;
        if (hdr->magic == QRX_MAGIC) {
            if (hdr->entry_off >= hdr->code_size ||
                sizeof(struct qrx_header) + hdr->code_size > (unsigned int)bytes) {
                vga_print("Header QRX1 tidak valid.\n", COLOR_CYAN);
                return -1;
            }
            entry_addr = USER_LOAD_ADDR + sizeof(struct qrx_header) + hdr->entry_off;
            if (hdr->bss_size > 0 &&
                sizeof(struct qrx_header) + hdr->code_size + hdr->bss_size <= USER_MAX_SIZE) {
                unsigned char* bss = (unsigned char*)(USER_LOAD_ADDR + sizeof(struct qrx_header) + hdr->code_size);
                for (unsigned int k = 0; k < hdr->bss_size; k++) bss[k] = 0;
            }
        }
    }

    vga_print("Menjalankan ", COLOR_CYAN);
    vga_print(name, COLOR_CYAN);
    vga_print(" di Ring 3 (isolated PD)...\n", COLOR_CYAN);

    int slot = paging_alloc_user_space();
    if (slot < 0) return -1;

    unsigned int user_pd = paging_setup_user_dir_slot(
        slot,
        USER_LOAD_ADDR,
        (unsigned int)user_stack
    );
    task_set_current_cr3(user_pd); /* diset sebelum CR3 aktif berubah: tick di antara dua baris ini tak boleh me-reload kernel PD lalu membuat kita masuk Ring 3 tanpa grant PAGE_USER */
    paging_switch_directory(user_pd);

    last_exit_code = 0;
    enter_usermode(entry_addr, (unsigned int)(user_stack + sizeof(user_stack)));

    paging_switch_directory(paging_get_kernel_dir());
    task_set_current_cr3(paging_get_kernel_dir());
    paging_free_user_space(slot);
    vga_print("Program selesai (exit=", COLOR_DEFAULT);
    vga_print_uint((unsigned int)last_exit_code, COLOR_GREEN);
    vga_print("), kembali ke shell (Ring 0).\n", COLOR_DEFAULT);
    return 0;
}
