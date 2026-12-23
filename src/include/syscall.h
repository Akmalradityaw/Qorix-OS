#ifndef SYSCALL_H
#define SYSCALL_H

#define SYS_WRITE      1
#define SYS_TICKS      2
#define SYS_EXIT       3
#define SYS_GETCHAR    4
#define SYS_CLEAR      5
#define SYS_READ       6
#define SYS_PUTCHAR    7
#define SYS_WRITE_FILE 8
#define SYS_RM_FILE    9
#define SYS_LIST_FILES 10
#define SYS_TRY_GETCHAR 11
#define SYS_GETARGS    12

#define QRX_MAGIC     0x31585251u /* "QRX1" little-endian */
#define QRX_ARG_MAX   128

struct qrx_header {
    unsigned int magic;       /* QRX_MAGIC */
    unsigned int entry_off;   /* Offset entry point dari USER_LOAD_ADDR */
    unsigned int code_size;   /* Ukuran kode/data yang dimuat */
    unsigned int bss_size;    /* Ukuran BSS yang di-nol-kan (opsional) */
} __attribute__((packed));

void syscall_run_usermode_demo(void);
void syscall_install_demo_bin(void);
int syscall_exec_file(const char* name);
void syscall_set_exit_code(int code);
int syscall_get_exit_code(void);
void syscall_set_exec_args(const char* args);

#endif
