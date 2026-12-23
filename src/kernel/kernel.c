#include "vga.h"
#include "tables.h"
#include "keyboard.h"
#include "io.h"
#include "memory.h"
#include "fs.h"
#include "paging.h"
#include "task.h"
#include "syscall.h"
#include "serial.h"
#include "ata.h"

static int str_eq(const char* a, const char* b) {
    while (*a && *b) {
        if (*a != *b) return 0;
        a++;
        b++;
    }
    return *a == *b;
}

static int starts_with(const char* str, const char* prefix) {
    while (*prefix) {
        if (*str != *prefix) return 0;
        str++;
        prefix++;
    }
    return 1;
}

static void execute_command(char* cmd) {
    if (str_eq(cmd, "")) return;

    if (str_eq(cmd, "help")) {
        vga_print("Perintah tersedia:\n", COLOR_DEFAULT);
        vga_print("  help               - tampilkan daftar perintah\n", COLOR_DEFAULT);
        vga_print("  clear              - bersihkan layar\n", COLOR_DEFAULT);
        vga_print("  ticks              - tampilkan detak timer IRQ0\n", COLOR_DEFAULT);
        vga_print("  mem                - cek pemakaian heap kmalloc/kfree\n", COLOR_DEFAULT);
        vga_print("  ls                 - daftar file di ramfs\n", COLOR_DEFAULT);
        vga_print("  touch <nama>       - buat file kosong\n", COLOR_DEFAULT);
        vga_print("  write <nama> <isi> - tulis teks ke file\n", COLOR_DEFAULT);
        vga_print("  cat <nama>         - baca isi file\n", COLOR_DEFAULT);
        vga_print("  rm <nama>          - hapus file\n", COLOR_DEFAULT);
        vga_print("  about              - info singkat OS\n", COLOR_DEFAULT);
        vga_print("  paging             - unit manajemen memory OS\n", COLOR_DEFAULT);
        vga_print("  sched              - demo preemptive multitasking\n", COLOR_DEFAULT);
        vga_print("  ps                 - daftar task\n", COLOR_DEFAULT);
        vga_print("  usermode           - demo Ring 3 + syscall int 0x80\n", COLOR_DEFAULT);
        vga_print("  log <pesan>        - kirim log ke serial COM1\n", COLOR_DEFAULT);
        vga_print("  diskwrite <pesan>  - tulis pesan ke sektor LBA 1 disk\n", COLOR_DEFAULT);
        vga_print("  diskread           - baca sektor LBA 1 dari disk\n", COLOR_DEFAULT);
        vga_print("  sync               - sinkronkan DiskFS ke disk.img\n", COLOR_DEFAULT);
        vga_print("  exec <nama> [arg...] - jalankan program dari DiskFS (Ring 3)\n", COLOR_DEFAULT);
        vga_print("  reboot             - restart mesin\n", COLOR_DEFAULT);
    } else if (str_eq(cmd, "clear")) {
        vga_clear();
    } else if (str_eq(cmd, "ticks")) {
        vga_print("Timer ticks: ", COLOR_DEFAULT);
        vga_print_uint(timer_get_ticks(), COLOR_GREEN);
        vga_putchar('\n', COLOR_DEFAULT);
    } else if (str_eq(cmd, "mem")) {
        vga_print("Heap total (bytes): ", COLOR_DEFAULT);
        vga_print_uint(memory_total(), COLOR_CYAN);
        vga_print("\nHeap terpakai     : ", COLOR_DEFAULT);
        vga_print_uint(memory_used(), COLOR_GREEN);
        vga_putchar('\n', COLOR_DEFAULT);
    } else if (str_eq(cmd, "ls")) {
        fs_list();
    } else if (starts_with(cmd, "touch ")) {
        if (fs_touch(cmd + 6) != 0) {
            vga_print("Gagal membuat file.\n", COLOR_DEFAULT);
        }
    } else if (starts_with(cmd, "write ")) {
        char* name = cmd + 6;
        char* space = name;
        while (*space && *space != ' ') space++;
        if (*space == '\0') {
            vga_print("Format: write <nama> <isi>\n", COLOR_DEFAULT);
            return;
        }
        *space = '\0';
        char* content = space + 1;
        if (fs_write(name, content) != 0) {
            vga_print("Gagal menulis file.\n", COLOR_DEFAULT);
        }
    } else if (starts_with(cmd, "cat ")) {
        if (fs_cat(cmd + 4) != 0) {
            vga_print("File tidak ditemukan.\n", COLOR_DEFAULT);
        }
    } else if (starts_with(cmd, "rm ")) {
        if (fs_rm(cmd + 3) != 0) {
            vga_print("File tidak ditemukan.\n", COLOR_DEFAULT);
        }
    } else if (starts_with(cmd, "log ")) {
        serial_log("SHELL", cmd + 4);
        vga_print("Terkirim ke COM1.\n", COLOR_GREEN);
    } else if (starts_with(cmd, "diskwrite ")) {
        unsigned char sector[ATA_SECTOR_SIZE];
        for (int i = 0; i < ATA_SECTOR_SIZE; i++) sector[i] = 0;
        const char* msg = cmd + 10;
        for (int i = 0; i < ATA_SECTOR_SIZE - 1 && msg[i] != '\0'; i++) {
            sector[i] = (unsigned char)msg[i];
        }
        if (ata_write_sector(1, sector) == 0) {
            vga_print("Tersimpan ke disk (LBA 1).\n", COLOR_GREEN);
            serial_log("ATA", "Tulis LBA 1 berhasil");
        } else {
            vga_print("Gagal menulis ke disk.\n", COLOR_DEFAULT);
        }
    } else if (str_eq(cmd, "diskread")) {
        unsigned char sector[ATA_SECTOR_SIZE];
        if (ata_read_sector(1, sector) == 0) {
            sector[ATA_SECTOR_SIZE - 1] = '\0';
            vga_print("Isi LBA 1: ", COLOR_CYAN);
            vga_print((const char*)sector, COLOR_DEFAULT);
            vga_putchar('\n', COLOR_DEFAULT);
        } else {
            vga_print("Gagal membaca dari disk.\n", COLOR_DEFAULT);
        }
    } else if (str_eq(cmd, "sync")) {
        if (fs_sync() == 0) {
            vga_print("DiskFS disinkronkan ke disk.img.\n", COLOR_GREEN);
        } else {
            vga_print("Gagal sinkronisasi DiskFS.\n", COLOR_DEFAULT);
        }
    } else if (starts_with(cmd, "exec ")) {
        char* name = cmd + 5;
        char* args = name;
        while (*args && *args != ' ') args++;
        if (*args) {
            *args = '\0';
            args++;
            while (*args == ' ') args++;
        }
        syscall_set_exec_args(args);
        if (syscall_exec_file(name) != 0) {
            vga_print("File program tidak ditemukan.\n", COLOR_DEFAULT);
        }
    } else if (str_eq(cmd, "about")) {
        vga_print("Qorix v3.0.0 (Stable Portfolio Release)\n", COLOR_CYAN);
    } else if (str_eq(cmd, "reboot")) {
        outb(0x64, 0xFE);
    } else if (str_eq(cmd, "paging")) {
        vga_print("Status paging: ", COLOR_DEFAULT);
        if (paging_is_enabled()) {
            vga_print("AKTIF (CR0.PG = 1)\n", COLOR_GREEN);
            vga_print("Identity map : ", COLOR_DEFAULT);
            vga_print_uint(paging_mapped_mb(), COLOR_CYAN);
            vga_print(" MB (4 KB/page)\n", COLOR_DEFAULT);
        } else {
            vga_print("NONAKTIF\n", COLOR_DEFAULT);
        }
    } else if (str_eq(cmd, "ps")) {
        task_list();
    } else if (str_eq(cmd, "sched")) {
        task_run_demo();
    } else if (str_eq(cmd, "usermode")) {
        syscall_run_usermode_demo();
    } else {
        vga_print("Perintah tidak dikenal: ", COLOR_DEFAULT);
        vga_print(cmd, COLOR_DEFAULT);
        vga_putchar('\n', COLOR_DEFAULT);
    }
}

#define HISTORY_MAX 10
#define CMD_MAX_LEN 128

static char history[HISTORY_MAX][CMD_MAX_LEN];
static int history_count = 0;

static void copy_str(char* dst, const char* src) {
    int i = 0;
    while (i < CMD_MAX_LEN - 1 && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void history_push(const char* cmd) {
    if (cmd[0] == '\0') return;
    if (history_count > 0 && str_eq(history[history_count - 1], cmd)) return;

    if (history_count < HISTORY_MAX) {
        copy_str(history[history_count++], cmd);
    } else {
        for (int i = 1; i < HISTORY_MAX; i++) {
            copy_str(history[i - 1], history[i]);
        }
        copy_str(history[HISTORY_MAX - 1], cmd);
    }
}

static void replace_input(char* buf, int* len, const char* next) {
    /* Prasyarat: kursor hardware di akhir baris (dijaga pemanggil) */
    int old_len = *len;
    for (int i = 0; i < old_len; i++) {
        vga_putchar('\b', COLOR_DEFAULT);
    }
    int i = 0;
    while (i < CMD_MAX_LEN - 1 && next[i] != '\0') {
        buf[i] = next[i];
        vga_putchar(next[i], COLOR_DEFAULT);
        i++;
    }
    for (int j = i; j < old_len; j++) vga_putchar(' ', COLOR_DEFAULT);   /* hapus sisa baris lama */
    for (int j = i; j < old_len; j++) vga_putchar('\b', COLOR_DEFAULT);   /* kembali ke akhir teks baru */
    buf[i] = '\0';
    *len = i;
}

/* Cetak ulang buffer[cursor..len) lalu bersihkan sisa tampilan lama
 * (old_len). Prasyarat: kursor hardware sudah di slot `cursor`;
 * dipakai mutasi yang menyisip/menghapus di tengah baris. */
static void redraw_tail(const char* buf, int len, int cursor, int old_len) {
    for (int i = cursor; i < len; i++) vga_putchar(buf[i], COLOR_DEFAULT);
    for (int i = len; i < old_len; i++) vga_putchar(' ', COLOR_DEFAULT);
    for (int i = 0; i < old_len - cursor; i++) vga_putchar('\b', COLOR_DEFAULT);
}

static const char* cmd_list[] = {
    "help", "clear", "ticks", "mem", "ls", "touch", "write", "cat", "rm",
    "log", "diskwrite", "diskread", "sync", "exec", "about", "reboot",
    "paging", "ps", "sched", "usermode"
};

void kernel_main(void) {
    serial_init();
    serial_irq_init();
    serial_log("BOOT", "Qorix v3.0.0 (Stable Portfolio Release) mulai inisialisasi...");

    gdt_init();
    serial_log("GDT", "GDT + TSS aktif");

    memory_init(1024 * 1024);
    serial_log("MEM", "Heap 1 MB aktif");

    paging_init();
    serial_log("PAGING", "Identity map 16 MB aktif (CR0.PG = 1)");

    if (ata_init() == 0) {
        serial_log("ATA", "Primary master disk siap");
    } else {
        serial_log("ATA", "Disk tidak terdeteksi");
    }

    fs_init();
    serial_log("FS", "RamFS siap");
    syscall_install_demo_bin();

    task_init();
    serial_log("TASK", "Scheduler siap");

    idt_init();
    serial_log("IDT", "IDT + IRQ0/IRQ1/IRQ4 + syscall 0x80 aktif");

    vga_clear();

    vga_print("Qorix v3.0.0 (Stable Portfolio Release)\n", COLOR_GREEN);
    vga_print("Ketik 'ls', 'cat readme.txt', atau 'help'.\n\n", COLOR_DEFAULT);

    char buffer[CMD_MAX_LEN];
    while (1) {
        vga_print("qorix> ", COLOR_CYAN);
        int len = 0;
        int cursor = 0; /* posisi sunting di dalam baris (0..len) */
        int hist_idx = history_count;

        while (1) {
            int c = keyboard_getchar();

            /* shortcut: Ctrl+C hanya membatalkan baris input — perintah yang sedang dieksekusi shell tak bisa dibatalkan (shell sinkron); pembatalan Ring 3 kini lewat SYS_GETCHAR, sisa ceiling: program tanpa syscall */
            if (c == 0x03) { /* Ctrl+C */
                vga_print("^C\n", COLOR_CYAN);
                len = 0;
                cursor = 0;
                buffer[0] = '\0';
                hist_idx = history_count;
                vga_print("qorix> ", COLOR_CYAN);
                continue;
            }

            if (c == 0x0C) { /* Ctrl+L */
                vga_clear();
                len = 0;
                cursor = 0;
                buffer[0] = '\0';
                hist_idx = history_count;
                vga_print("qorix> ", COLOR_CYAN);
                continue;
            }

            /* shortcut: 0x04 diteruskan apa adanya sebagai char biasa ke Ring 3 — program tak bisa membedakan EOF dari '^D' biasa; upgrade path: SYS_GETCHAR mengembalikan 0 untuk EOF */
            if (c == 0x04) { /* Ctrl+D (EOF) */
                if (len == 0) {
                    vga_print("(EOF)\n", COLOR_CYAN);
                    vga_print("qorix> ", COLOR_CYAN);
                }
                /* baris tidak kosong: abaikan agar teks yang diketik tidak hilang */
                continue;
            }

            if (c == '\n') {
                vga_putchar('\n', COLOR_DEFAULT);
                buffer[len] = '\0';
                history_push(buffer);
                execute_command(buffer);
                break;
            } else if (c == '\b') {
                if (cursor > 0) {
                    int old_len = len;
                    vga_putchar('\b', COLOR_DEFAULT);
                    cursor--;
                    for (int i = cursor; i < old_len - 1; i++) buffer[i] = buffer[i + 1];
                    len--;
                    buffer[len] = '\0';
                    redraw_tail(buffer, len, cursor, old_len);
                }
            } else if (c == KEY_DELETE) {
                if (cursor < len) {
                    int old_len = len;
                    for (int i = cursor; i < old_len - 1; i++) buffer[i] = buffer[i + 1];
                    len--;
                    buffer[len] = '\0';
                    redraw_tail(buffer, len, cursor, old_len);
                }
            } else if (c == KEY_LEFT) {
                if (cursor > 0) {
                    vga_putchar('\b', COLOR_DEFAULT);
                    cursor--;
                }
            } else if (c == KEY_RIGHT) {
                if (cursor < len) {
                    vga_putchar(buffer[cursor], COLOR_DEFAULT); /* cetak ulang char di bawah kursor = maju 1 sel */
                    cursor++;
                }
            } else if (c == KEY_HOME) {
                while (cursor > 0) {
                    vga_putchar('\b', COLOR_DEFAULT);
                    cursor--;
                }
            } else if (c == KEY_END) {
                while (cursor < len) {
                    vga_putchar(buffer[cursor], COLOR_DEFAULT);
                    cursor++;
                }
            } else if (c == KEY_UP) {
                while (cursor < len) { /* riwayat selalu dari akhir baris */
                    vga_putchar(buffer[cursor], COLOR_DEFAULT);
                    cursor++;
                }
                if (hist_idx > 0) {
                    hist_idx--;
                    replace_input(buffer, &len, history[hist_idx]);
                    cursor = len;
                }
            } else if (c == KEY_DOWN) {
                while (cursor < len) {
                    vga_putchar(buffer[cursor], COLOR_DEFAULT);
                    cursor++;
                }
                if (hist_idx < history_count) {
                    hist_idx++;
                    if (hist_idx == history_count) {
                        replace_input(buffer, &len, "");
                    } else {
                        replace_input(buffer, &len, history[hist_idx]);
                    }
                    cursor = len;
                }
            } else if (c == '\t') {
                /* shortcut: Tab hanya saat kursor di akhir baris, melengkapi kata pertama (perintah) atau sisa setelah spasi pertama (nama file) — tanpa common-prefix saat kandidat banyak dan tanpa argumen ke-2; upgrade path: parser token + completion per posisi kursor */
                if (cursor == len) {
                    int sp = -1;
                    for (int i = 0; i < cursor; i++) {
                        if (buffer[i] == ' ') {
                            sp = i;
                            break;
                        }
                    }
                    int base = (sp < 0) ? 0 : sp + 1;
                    char prefix[CMD_MAX_LEN];
                    int plen = cursor - base;
                    for (int i = 0; i < plen; i++) prefix[i] = buffer[base + i];
                    prefix[plen] = '\0';

                    char hits[20][FS_MAX_NAME];
                    int nh = 0;
                    if (sp < 0) {
                        for (unsigned int i = 0; i < sizeof(cmd_list) / sizeof(cmd_list[0]); i++) {
                            if (!starts_with(cmd_list[i], prefix)) continue;
                            int j = 0;
                            while (cmd_list[i][j] && j < FS_MAX_NAME - 1) {
                                hits[nh][j] = cmd_list[i][j];
                                j++;
                            }
                            hits[nh][j] = '\0';
                            nh++;
                        }
                    } else {
                        nh = fs_prefix_list(prefix, hits, 20);
                    }

                    if (nh == 1) {
                        int old_len = len;
                        int n = 0;
                        while (hits[0][n] && base + n < CMD_MAX_LEN - 1) {
                            buffer[base + n] = hits[0][n];
                            n++;
                        }
                        len = base + n;
                        if (sp < 0 && len < CMD_MAX_LEN - 1) buffer[len++] = ' '; /* ex → "exec " */
                        buffer[len] = '\0';
                        for (int i = 0; i < old_len; i++) vga_putchar('\b', COLOR_DEFAULT);
                        for (int i = 0; i < len; i++) vga_putchar(buffer[i], COLOR_DEFAULT);
                        for (int i = len; i < old_len; i++) vga_putchar(' ', COLOR_DEFAULT);
                        for (int i = len; i < old_len; i++) vga_putchar('\b', COLOR_DEFAULT);
                        cursor = len;
                    } else if (nh > 1) {
                        vga_putchar('\n', COLOR_DEFAULT);
                        for (int i = 0; i < nh; i++) {
                            vga_print(hits[i], COLOR_DEFAULT);
                            vga_print("  ", COLOR_DEFAULT);
                        }
                        vga_putchar('\n', COLOR_DEFAULT);
                        vga_print("qorix> ", COLOR_CYAN);
                        for (int i = 0; i < len; i++) vga_putchar(buffer[i], COLOR_DEFAULT);
                    }
                }
            } else if (c >= 0x20 && c < 0x7F && len < CMD_MAX_LEN - 1) {
                for (int i = len; i > cursor; i--) buffer[i] = buffer[i - 1];
                buffer[cursor] = (char)c;
                len++;
                buffer[len] = '\0';
                for (int i = cursor; i < len; i++) vga_putchar(buffer[i], COLOR_DEFAULT);
                for (int i = len; i > cursor + 1; i--) vga_putchar('\b', COLOR_DEFAULT);
                cursor++;
            }
        }
    }
}
