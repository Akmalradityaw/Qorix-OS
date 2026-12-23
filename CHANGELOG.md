# Changelog

Semua perubahan penting pada proyek **Qorix** didokumentasikan dalam file ini.

Format mengikuti panduan *Keep a Changelog* dan penomoran versi mengacu pada *Semantic Versioning*.

---

## [Unreleased]

### Planned

* Relokasi biner QRX1 (kini biner tetap hanya muat di satu alamat `0x00400000`) dan penjadwalan program `exec` sebagai task scheduler (shell masih terblokir selama program berjalan).
* ELF loader standar serta `argv`/`argc` terstruktur di user stack (kini `SYS_GETARGS` hanya mengembalikan satu string datar).
* Sinyal `Ctrl+C` untuk program Ring 3 *busy-loop* tanpa syscall (kini hanya program yang memanggil `SYS_GETCHAR`/`SYS_TRY_GETCHAR` yang bisa dibatalkan).
* Panic Ring 0 dengan dump register penuh.

---

## [3.0.0] - 2026-12-23

### Added

* **Utilitas Ring 3 pertama berformat `QRX1`:** `src/user/calc.asm` (`calc.bin`, 513 bytes) dengan header 16 byte `QRX1`, membaca argumen lewat `SYS_GETARGS` (`12`) format `<angka1> <op> <angka2>` (`+`, `-`, `*`, `/`), mencetak hasil lewat `SYS_WRITE`, `exit=0` untuk sukses dan `exit=1` untuk baris `Usage:` maupun pembagian dengan nol.
* Embedding `calc.bin` di `src/boot/user_prog.asm` (`incbin`), aturan build `build/calc.bin` pada `Makefile`, dan pendaftaran di `syscall_install_demo_bin()` dengan flag `FS_FLAG_SYSTEM`.
* Sinkronisasi dokumentasi final (`README.md`, `CHANGELOG.md`, `ARCHITECTURE.md`) yang akurat dari `v1.0.0` sampai `v3.0.0` untuk portofolio **Hexaverse Technology**.

### Changed

* Banner boot, perintah `about`, dan log `[BOOT]` → `Qorix v3.0.0 (Stable Portfolio Release)`.

---

## [2.5.0] - 2026-12-22

### Added

* **Format header biner `QRX1`:** `struct qrx_header` (16 byte: `magic 0x31585251`, `entry_off`, `code_size`, `bss_size`) di `src/include/syscall.h`. Loader `syscall_exec_file()` memvalidasi magic dan batas field (`Header QRX1 tidak valid.`), menghitung `entry_addr = 0x00400000 + 16 + entry_off`, lalu men-*zero-fill* BSS dalam batas `USER_MAX_SIZE`. Biner flat lama tanpa magic tetap jalan sebagai fallback.
* **`SYS_GETARGS` (`12`):** mengembalikan string argumen yang disetel shell melalui `syscall_set_exec_args()` ke buffer Ring 3, dengan validasi `is_valid_user_ptr()`.
* **Argumen `exec <nama> [arg...]`:** cabang `exec` di `kernel.c` memisahkan nama file (kata pertama) dari sisa string argumen (spasi pemisah dilewati).

### Changed

* **Perintah `usermode` kini menjalankan `hello.bin` dari DiskFS** lewat `syscall_exec_file()`; `user_program()` yang hardcoded dan helper `syscall1()` dihapus sepenuhnya, sehingga tidak ada lagi pemberian `PAGE_USER` ke halaman `.text` kernel (lubang kecil sejak `v1.8.0`).
* Wrapper `paging_setup_user_dir()` (slot 0) dihapus dari `paging.c`/`paging.h` — hanya `paging_setup_user_dir_slot()` yang aktif dipakai.

---

## [2.4.0] - 2026-12-22

### Added

* **Tabel scancode extended `0xE0` lengkap:** `ext_map[128]` di `keyboard.c` untuk `KEY_UP` (`0x80`), `KEY_DOWN` (`0x81`), `KEY_LEFT` (`0x82`), `KEY_RIGHT` (`0x83`), `KEY_HOME` (`0x84`), `KEY_END` (`0x85`), dan `KEY_DELETE` (`0x86`) di `keyboard.h`; penanganan Right Ctrl `E0 1D`/`E0 9D` dipertahankan dan hanya scancode *make* yang didorong ke buffer.
* **Edit tengah baris di shell:** variabel `cursor` (`0..len`) dengan gerak Left/Right/Home/End, penyisipan karakter di tengah baris, dan Delete — semuanya digambar ulang relatif (`redraw_tail()`) agar kebal masalah scroll.
* **Autocomplete `Tab`:** kata pertama dicocokkan dengan daftar perintah (`cmd_list`, 20 entri), sesudah spasi pertama dengan nama file lewat `fs_prefix_list()` baru di `fs.c`. Satu kecocokan → baris dilengkapi otomatis (`ex` → `exec `; file tanpa spasi tambahan), banyak kecocokan → daftar kandidat + prompt digambar ulang.

### Changed

* `keyboard_getchar()` kini mengembalikan `int` (nilai `unsigned char`) agar kode `KEY_* > 127` tidak tertelan `char` signed.
* `replace_input()` (riwayat perintah) kini menghapus sisa baris lama — memperbaiki perintah riwayat yang lebih pendek meninggalkan karakter sisa.
* Karakter non-printable (`< 0x20`) tidak lagi masuk buffer baris input shell.

---

## [2.3.0] - 2026-12-22

### Added

* **Preemptive Ring 3 context switch:** `irq0_stub` kini menyimpan dan memulihkan `ds`/`es`/`fs`/`gs` (dari Ring 3 maupun Ring 0); `task_schedule()` memuat `CR3` task terpilih (dibandingkan dengan CR3 aktif lebih dulu), menyetel `tss.esp0` per task lewat `tss_set_kernel_stack()`, dan melewati task yang sedang menunggu input agar tidak menahan CPU.
* **Wait-queue input:** field `waiting_input` pada `struct task`, `task_mark_waiting_input()` dari `SYS_GETCHAR`, dan `task_wake_input()` yang dipanggil di dalam `push_char()` (semua jalur karakter, termasuk panah riwayat). `SYS_GETCHAR` kini berputar `keyboard_try_getchar()` → `sti; hlt; cli` sehingga CPU idle saat menunggu dan terbangun seketika oleh IRQ1.
* `task_yield()` (`int $0x20`) dan 4 slot segmen `0x10` pada frame awal `task_create()` agar cocok dengan stub baru.

### Changed

* Banner → `Qorix v2.3.0 (Preemptive Ring 3 Context & Wait-Queue Input)`; `syscall_exec_file()` dan demo `usermode` menyetel `tasks[].cr3` sebelum dan sesudah transisi Ring 3.

---

## [2.2.0] - 2026-12-22

### Changed

* **Upgrade DiskFS ke v3 (Mini-FAT alokasi dinamis):** `FS_VERSION = 3`; tabel FAT 512 × `unsigned short` di LBA `35–36` (`FAT_FREE = 0x0000`, `FAT_EOC = 0xFFFF`), area data bebas di LBA `37–548` (512 blok). `fs_disk_meta` mendapat field `first_block` (2 byte dari ruang `pad`). `FS_SECTORS_PER_FILE` dihapus; `USER_MAX_SIZE` dikunci `4096` (tepat satu halaman `PAGE_USER` di `0x00400000`), terpisah dari `FS_MAX_DATA` (`16384`).
* `fs_load()`, `fs_write_bin()`, dan `fs_rm()` sadar-rantai: pembacaan lewat RAM cache (*write-through*), pembebasan rantai penuh dengan guard rantai berputar, *zero-fill* bila rantai terpotong, dan pembersihan ke kondisi kosong pada ENOSPC/IO error. Jalur format menuliskan ulang FAT ke disk.
* **Boot dengan superblock v3 memformat ulang `disk.img` secara otomatis — isi file lama (v1/v2) ikut terhapus** (dipahami dan diterima saat rilis). `FS_MAGIC 0x4D594F53` tetap tidak berubah.

---

## [2.1.0] - 2026-12-21

### Added

* **`SYS_TRY_GETCHAR` (`11`)** dan `keyboard_try_getchar()` — pembacaan keyboard non-blocking (mengembalikan `-1` bila buffer kosong).
* **Pool address space user:** `MAX_USER_SPACES = 4` slot page directory user statis di `paging.c` (`paging_alloc_user_space()`, `paging_free_user_space()`, `paging_setup_user_dir_slot()`); `exec` mengalokasikan slot saat mulai dan membebaskannya saat selesai (kebocoran slot tertutup, terverifikasi lewat fault).
* `struct task` mendapat field `cr3` dan `pd_slot` (`-1` untuk task kernel).

---

## [2.0.5] - 2026-12-21

### Added

* **PIT 100 Hz** (`pit_init(100)` dipanggil di `idt_init()` sebelum `sti`) — *time slice* 2 tick kini = 20 ms.
* **Serial RX:** `serial_irq_init()`, `serial_irq_handler()`, dan `serial_try_getchar()` dengan *ring buffer* (IRQ4 di-unmask di PIC) — karakter dari host masuk ke antrean input yang sama dengan keyboard.
* Stub `irq4_stub` di `src/boot/tables.asm`.

---

## [2.0.4] - 2026-12-21

### Added

* **Timeout pada polling ATA:** `ata_wait_bsy()` dan `ata_wait_drq()` dengan `ATA_TIMEOUT 100000` serta cek flag `ATA_SR_DF` (device fault); seluruh pemanggil memeriksa nilai kembalian sehingga disk yang tidak merespons tidak lagi menggantung boot.
* Helper transfer `ata_read_sectors()` / `ata_write_sectors()` (kini dipakai jalur baca/tulis DiskFS).
* Persiapan unmask IRQ4 di mask PIC.

---

## [2.0.3] - 2026-12-21

### Added

* **Pengecekan `CS` di `exception_handler`** (`from_user = (cs & 3) == 3`): exception yang terjadi di Ring 0 tidak lagi dianggap berasal dari Ring 3; `isr_common_stub` mendorong CS + *error code* + vektor (`add esp, 12`).
* **`Ctrl+D` (EOF) di shell:** pada baris kosong mencetak `(EOF)` dan membuka prompt baru; pada baris terisi diabaikan agar ketikan tidak hilang. `SYS_GETCHAR` meneruskan `0x04` apa adanya ke Ring 3.
* Reset `hist_idx` saat `^C`/`^L`; header `app.asm` → `[Qorix Ring 3 App v2.0]`.

---

## [2.0.2] - 2026-12-21

### Added

* **Flag `FS_FLAG_SYSTEM` di metadata DiskFS** (field `flags` 4 byte sesudah `name`, offset 40) — menggantikan daftar nama hardcode di `is_protected_file()`; seluruh biner bawaan ditandai `FS_FLAG_SYSTEM` saat boot sehingga tidak bisa ditimpa/dihapus lewat syscall Ring 3.
* **`Ctrl+C` membatalkan program Ring 3 yang sedang menunggu di `SYS_GETCHAR`** (`^C` + `exit = 130`), tidak hanya baris input shell.

---

## [2.0.1] - 2026-12-20

### Added

* **Keyboard Control Shortcuts** di driver PS/2 (`src/drivers/keyboard.c`): pelacakan Left/Right Ctrl (`0x1D`/`0x9D`, termasuk `E0 1D`/`E0 9D` di `extended_sc`) dengan pengiriman EOI `0x20` di setiap jalur return agar bit *in-service* PIC tidak macet.
* `Ctrl+C` (`0x03`, ETX) di shell `kernel.c` untuk membatalkan baris input saat ini (`^C`) dan menampilkan ulang prompt `qorix>`.
* `Ctrl+L` (`0x0C`, FF) di shell `kernel.c` untuk membersihkan layar VGA dan menggambar ulang prompt `qorix>`.
* Pembaruan banner boot & perintah `about` ke `Qorix v2.0.1 (Keyboard Shortcuts: Ctrl+C & Ctrl+L)`.

---

## [2.0.0] - 2026-12-20

### Added

* **Generic Exception Handler** untuk seluruh vektor CPU `0–31`: makro `ISR_NOERRCODE`/`ISR_ERRCODE` dan `isr_common_stub` di `src/boot/tables.asm`, serta tabel `exception_names[32]` dan `exception_handler()` di `src/kernel/tables.c`. Vektor `14` (`#PF`) tetap menggunakan `isr_pf_stub`.
* **Exit Code pada `SYS_EXIT`**: `syscall_set_exit_code()` / `syscall_get_exit_code()` di `src/kernel/syscall.c`. Setelah `exec` kembali ke Ring 0, shell mencetak `Program selesai (exit=N), kembali ke shell (Ring 0).`; proses yang dihentikan oleh `#PF` tercatat dengan exit code `128 + 14 = 142`.

---

## [1.9.0] - 2026-12-19

### Added

* **Page Fault (`#PF`, INT 14) Handler**: `isr_pf_stub` di `src/boot/tables.asm` dan `page_fault_handler()` di `src/kernel/tables.c` yang membaca register `CR2` dan *error code*, beralih kembali ke `kernel_page_dir` sebelum mencetak/melakukan log serial, menghentikan proses Ring 3 via `usermode_return()`, atau memicu kernel panic (`cli`/`hlt`) bila berasal dari Ring 0.
* Program uji isolasi `src/user/fault.asm` (`fault.bin`, 103 bytes) yang mencoba menulis langsung ke VGA `0xB8000` dari Ring 3 dan tertangkap sebagai `Err=0x00000007 (Ring 3, Write, Protection)`.

---

## [1.8.0] - 2026-12-19

### Added

* **Isolasi Ruang Alamat User Mode** melalui `user_page_dir` terpisah di `src/kernel/paging.c` (`paging_switch_directory()`, `paging_get_kernel_dir()`, `paging_setup_user_dir()`, dan helper `grant_user_page()`).
* `user_stack` di `src/kernel/syscall.c` diratakan ke batas halaman (`__attribute__((aligned(4096)))`).

### Changed

* Seluruh 16 MB *identity map* di `kernel_page_dir` dan `user_page_dir` kini bersifat *supervisor-only* (tanpa `PAGE_USER`). Flag `PAGE_USER` hanya diberikan pada halaman kode user (`0x00400000`) dan `user_stack` saat memasuki Ring 3.

---

## [1.7.0] - 2026-12-19

### Added

* **Syscall Hardening** di `src/kernel/syscall.c`: validasi rentang alamat pointer Ring 3 (`is_in_range()`, `is_valid_user_ptr()`, `copy_user_cstr()`), penyalinan data tulis ke buffer kernel statis `data_buf[4096]`, serta proteksi file sistem bawaan (`is_protected_file()` untuk `hello.bin`, `app.bin`, `note.bin`, `fault.bin`) agar tidak dapat ditimpa atau dihapus lewat syscall.

---

## [1.6.0] - 2026-12-19

### Added

* Ekspansi system call operasi file dari Ring 3: `SYS_WRITE_FILE` (`8`), `SYS_RM_FILE` (`9`), dan `SYS_LIST_FILES` (`10`).
* Mini-aplikasi penulis catatan interaktif `src/user/note.asm` (`note.bin`, 742 bytes).

---

## [1.5.0] - 2026-12-19

### Changed

* **Upgrade DiskFS ke v2 (Multi-Sector *fixed-extent*)**: `FS_VERSION` naik ke `2`, `FS_SECTORS_PER_FILE` menjadi `8` (`FS_MAX_DATA = 4096` bytes/file).
* Tata letak disk diperbarui: superblock di LBA `2`, metadata 32 slot di LBA `3–34`, area data file di LBA `35–290`.
* `USER_MAX_SIZE` di `src/kernel/syscall.c` disesuaikan mengikuti `FS_MAX_DATA` (4096 bytes).
* Konstanta on-disk `FS_MAGIC 0x4D594F53` (`"MYOS"`) sengaja tetap dipertahankan.

---

## [1.4.0] - 2026-12-18

### Added

* System call interaktif untuk program Ring 3: `SYS_GETCHAR` (`4`), `SYS_CLEAR` (`5`), `SYS_READ` (`6`), dan `SYS_PUTCHAR` (`7`). `SYS_GETCHAR` menyalakan `sti` selama menunggu input keyboard lalu mengembalikan `cli`.
* Aplikasi interaktif Ring 3 `src/user/app.asm` (`app.bin`, 522 bytes).

### Changed

* **Rebrand proyek `MyOS` → `Qorix`** (bagian dari ekosistem **Hexaverse Technology**): prompt shell `qorix>`, menu GRUB `menuentry "Qorix"`, dan artefak build `qorix.iso`. Konstanta on-disk `FS_MAGIC 0x4D594F53` (`"MYOS"`) sengaja dipertahankan.

---

## \[1.3.0\] - 2026-12-18

### Added

* **Flat Binary Loader di Ring 3 (`exec <nama>`):** Memuat kode biner mentah dari `DiskFS` ke alamat `0x00400000` (4 MB) lalu mengeksekusinya di User Mode via `enter_usermode`.
* Helper *binary-safe* `fs_write_bin()` dan `fs_read_bin()` pada `src/include/fs.h` dan `src/kernel/fs.c` agar byte `0x00` pada kode mesin tidak memotong data file.
* Program demo Ring 3 *position-independent* `src/user/hello.asm` (78 byte) yang memanggil `SYS_WRITE` dan `SYS_EXIT`.
* `src/boot/user_prog.asm` untuk menyematkan `build/hello.bin` menggunakan direktif `incbin` NASM.
* `syscall_install_demo_bin()` untuk otomatis menyalin `hello.bin` ke `DiskFS` saat kernel mulai.
* Aturan build `build/hello.bin` dan `build/user_prog.o` pada `Makefile`.

### Verified

* `hello.bin` muncul di `ls` (78 bytes), berhasil dijalankan dengan `exec hello.bin`, menampilkan `[DiskFS -> Ring 3] hello.bin berhasil dieksekusi!`, dan kembali ke shell Ring 0 tanpa merusak isi `DiskFS`.

---

## \[1.2.0\] - 2026-12-18

### Added

* Dukungan tombol **Shift** (kiri `0x2A` dan kanan `0x36`), **Caps Lock** (`0x3A`), huruf kapital, serta pemetaan simbol (`scancode_shift_map`) di `src/drivers/keyboard.c`.
* Penanganan *extended scancode* (`0xE0`) untuk tombol **Panah Atas** (`KEY_UP = 0x11`) dan **Panah Bawah** (`KEY_DOWN = 0x12`) di `src/include/keyboard.h` dan `src/drivers/keyboard.c`.
* Fitur **Command History** di `src/kernel/kernel.c` yang menyimpan hingga 10 perintah terakhir beserta *helper* `history_push()` dan `replace_input()`.

### Verified

* Input huruf besar dan simbol berjalan normal (`write Halo.txt Halo DUNIA!`, `cat Halo.txt`), serta navigasi riwayat perintah berfungsi.

---

## \[1.1.0\] - 2026-12-18

### Added

* **Persistent DiskFS:** Integrasi *filesystem* in-memory dengan driver disk **ATA PIO**.
* Tata letak disk: Superblock di **LBA 2** (*magic number* `0x4D594F53` / `"MYOS"`, versi `1`) dan 32 slot file pada **LBA 3–34** (1 sektor per file, `FS_MAX_DATA = 472`).
* Fungsi `fs_sync()` dan `fs_load()`, serta perintah shell `sync`.
* Penyimpanan otomatis ke disk pada setiap operasi `touch`, `write`, dan `rm`.

### Changed

* Urutan inisialisasi pada `kernel_main()` diubah agar `ata_init()` dipanggil **sebelum** `fs_init()`.
* `fs_init()` otomatis memuat ulang isi file dari `disk.img` jika superblock valid, atau memformat baru beserta `readme.txt` jika belum ada.

### Verified

* File yang dibuat (`catatan.txt`, `ini simpan permanen`) tetap ada dan dapat dibaca setelah *reboot*.

---

## \[1.0.0\] - 2026-12-18

### Added

* Helper I/O port 16-bit (`inw` dan `outw`) pada `src/include/io.h`.
* **Driver Disk ATA/IDE PIO (28-bit LBA)** pada `src/include/ata.h` dan `src/drivers/ata.c` untuk Primary Master (`0x1F0`) lengkap dengan perintah `IDENTIFY`, `read`, `write`, dan `FLUSH`.
* Perintah shell `diskwrite <pesan>` dan `diskread` yang menguji sektor LBA `1`.
* Pembuatan disk image virtual `disk.img` (1 MB / 2048 sektor) pada `Makefile` dan pemasangan `-drive file=disk.img,format=raw,bus=0,unit=0` pada QEMU.

### Verified

* Data `"halo dari disk permanen"` pada LBA `1` tetap terbaca utuh setelah perintah `reboot`.

---

## \[0.9.0\] - 2026-12-18

### Added

* **Driver Serial Port COM1 (UART 16550, `0x3F8`)** pada `src/include/serial.h` dan `src/drivers/serial.c` (38400 baud, format 8N1, FIFO, *loopback test*).
* Fungsi `serial_init()`, `serial_putchar()`, `serial_print()`, `serial_print_uint()`, dan `serial_log()`.
* Logging seluruh tahapan *boot* ke serial host (`[BOOT]`, `[GDT]`, `[MEM]`, `[PAGING]`, `[FS]`, `[TASK]`, `[IDT]`).
* Perintah shell `log <pesan>` untuk mengirim log berlabel `[SHELL]`.
* Flag `-serial stdio` pada target `run` di `Makefile` agar output COM1 tampil langsung di terminal Debian.

---

## \[0.8.0\] - 2026-12-18

### Added

* **Preemptive Multitasking** berbasis *timer* IRQ0 (PIT) dengan *time slice* 2 *tick* (`TIME_SLICE = 2`).
* Fungsi `task_schedule(unsigned int current_esp)` di `src/kernel/task.c` dan `timer_irq_handler()` di `src/kernel/tables.c` (EOI dikirim sebelum pergantian *stack*).
* Pembentukan *interrupt stack frame* sintetis (`EFLAGS = 0x202`, `CS = 0x08`, `EIP`, dan register `pusha`) untuk setiap task baru.

### Changed

* `irq0_stub` pada `src/boot/tables.asm` diperbarui untuk menukar `esp` dengan nilai kembalian dari `timer_irq_handler`.
* `worker_a` dan `worker_b` berjalan otomatis secara bergantian tanpa panggilan manual `task_yield()`.
* `task_init()` dipanggil sebelum `idt_init()` pada `kernel_main()` agar struktur task siap saat interrupt pertama masuk.

### Deprecated

* `src/boot/switch.asm` (*cooperative context switch* dari `v0.6.0`) tidak lagi diperlukan.

### Verified

* Perintah `sched` menjalankan `worker_a` dan `worker_b` berselang-seling (`preempt step 1–3`) dan `ps` melaporkan status `READY`/`DONE` dengan benar.

---

## \[0.7.0\] - 2026-12-18

### Added

* **User Mode (Ring 3) & TSS:** Perluasan GDT menjadi 6 entri (`Null`, Kernel Code `0x08`, Kernel Data `0x10`, User Code `0x18`/`0x1B`, User Data `0x20`/`0x23`, dan TSS `0x28`), dilengkapi `tss_flush` dan *kernel interrupt stack* 4 KB (`tss.esp0`).
* **System Call Gate (`int 0x80`):** IDT vektor `0x80` dengan hak akses `DPL = 3` (`0xEE`) dan stub `isr_syscall_stub`.
* Modul `src/include/syscall.h` dan `src/kernel/syscall.c` dengan implementasi `SYS_WRITE` (`1`), `SYS_TICKS` (`2`), dan `SYS_EXIT` (`3`).
* Rutin Assembly `enter_usermode` (lompat ke Ring 3 via `iret` dengan `IF` aktif) dan `usermode_return`.
* Perintah shell `usermode` untuk memverifikasi eksekusi kode di `CPL = 3`.

### Changed

* Flag `PAGE_USER` (`0x4`) ditambahkan pada entri *page directory* dan *page table* di `src/kernel/paging.c` agar kode Ring 3 tidak memicu *Page Fault*.

### Verified

* Output `[Ring 3] Terverifikasi: CPL = 3` dan pembacaan `SYS_TICKS` berhasil dieksekusi, lalu kembali ke shell Ring 0 dengan stabil.

---

## \[0.6.0\] - 2026-12-18

### Added

* **Cooperative Multitasking:** Rutin *context switch* di `src/boot/switch.asm` (`switch_to_task`) yang menyimpan dan memulihkan register *callee-saved* (`ebp`, `ebx`, `esi`, `edi`) serta menukar `esp`.
* Modul `src/include/task.h` dan `src/kernel/task.c` dengan dukungan hingga 8 tugas (`MAX_TASKS = 8`), alokasi *stack* 4 KB per tugas dari heap, `task_yield()`, dan `task_exit()`.
* Perintah shell `sched` (demo `worker_a` & `worker_b`) dan `ps` (daftar status tugas).

### Verified

* `worker_a` dan `worker_b` berjalan berselang-seling (`langkah 1` → `1` → `2` → `2` → `3` → `3`) dan keduanya tercatat berstatus `DONE` pada `ps`.

---

## \[0.5.0\] - 2026-12-18

### Added

* **Paging (Virtual Memory):** Modul `src/include/paging.h` dan `src/kernel/paging.c`.
* 1 *Page Directory* dan 4 *Page Table* (rata 4 KB) yang memetakan **16 MB pertama** secara *identity mapping* (`0x00000000`–`0x00FFFFFF`, 4 KB per halaman).
* Aktivasi MMU x86 dengan memuat register `CR3` dan menyalakan bit `PG` (bit 31) pada `CR0`.
* Perintah shell `paging` untuk menampilkan status `CR0.PG = 1` dan ukuran pemetaan.

### Verified

* Kernel, `ls`, dan `mem` tetap berjalan stabil tanpa *triple fault* setelah paging aktif.

---

## \[0.4.0\] - 2026-12-18

### Added

* **In-Memory Filesystem (`ramfs`):** Modul `src/include/fs.h` dan `src/kernel/fs.c` (maks. 32 file, nama maks. 32 karakter) yang menyimpan isi file secara dinamis di heap menggunakan `kmalloc`/`kfree`.
* File bawaan `readme.txt` yang dibuat saat boot.
* Parser argumen perintah shell dan perintah `ls`, `touch <nama>`, `write <nama> <isi>`, `cat <nama>`, dan `rm <nama>`.

### Verified

* Pemakaian heap naik saat `write catatan.txt` (`40` → `64` bytes) dan kembali turun setelah `rm catatan.txt` (`64` → `40` bytes).

---

## \[0.3.0\] - 2026-12-18

### Added

* Simbol `kernel_end = .;` pada `linker.ld` tepat setelah bagian `.bss`.
* **Kernel Heap Allocator (`kmalloc`/`kfree`):** Modul `src/include/memory.h` dan `src/kernel/memory.c` dengan *free-list linked list*, ukuran heap 1 MB (`1048576` bytes), *alignment* 8 byte, pemecahan blok (*splitting*), dan penggabungan blok kosong bersebelahan (*coalescing*).
* Perintah shell `mem` untuk menguji alokasi dan pembebasan memori.

### Fixed

* Memperbaiki penempatan blok perintah `mem` di `src/kernel/kernel.c` yang sempat berada di dalam `kernel_main()` (memicu error `cmd undeclared`) dan menambahkan panggilan `memory_init(1024 * 1024)`.

### Verified

* Perintah `mem` berhasil mengalokasikan `384` bytes (`128 + 256`) dan mengembalikan pemakaian ke `0` setelah `kfree`.

---

## \[0.2.0\] - 2026-12-18

### Added

* Refactoring struktur folder proyek menjadi `src/boot/`, `src/include/`, `src/kernel/`, dan `src/drivers/`.
* **GDT & IDT:** Modul `src/boot/tables.asm`, `src/include/tables.h`, dan `src/kernel/tables.c` (GDT 3 entri, IDT 256 entri, *remapping* PIC Master/Slave ke vektor 32–47).
* **Hardware Interrupt:** Timer PIT (`IRQ0`, vektor 32) dan PS/2 keyboard (`IRQ1`, vektor 33) dengan *ring buffer* 64 byte di `src/drivers/keyboard.c`.
* Optimalisasi CPU menggunakan instruksi `hlt` sambil menunggu interrupt keyboard.
* Modularisasi driver VGA (`src/include/vga.h`, `src/drivers/vga.c`) dengan fungsi `vga_print_uint()` dan helper port I/O (`src/include/io.h`).
* Perintah shell `ticks` untuk memantau detak timer `IRQ0`.

### Verified

* Nilai `ticks` terus bertambah di latar belakang (`298` → `542`) sementara shell tetap responsif terhadap ketikan.

---

## \[0.1.0\] - 2026-12-18

### Added

* Persiapan lingkungan **WSL2 Debian** dengan pembatasan RAM 2 GB / 2 vCPU via `.wslconfig` dan instalasi toolchain (`nasm`, `gcc`, `binutils`, `grub-pc-bin`, `grub-common`, `xorriso`, `qemu-system-x86`, `make`).
* Bootloader **GRUB Multiboot** (`boot.asm` dengan *magic number* `0x1BADB002`, `stack` 8 KB, `iso/boot/grub/grub.cfg`) dan `linker.ld` (load address `1M`).
* Kernel pertama `kernel.c` (*freestanding* 32-bit) yang mencetak teks langsung ke VGA text buffer (`0xB8000`).
* `Makefile` untuk otomasi kompilasi, pembuatan `myos.iso`, dan eksekusi di QEMU (`make run`).
* Iterasi shell awal berbasis *polling* port keyboard (`0x60`/`0x64`) dengan *inline assembly* (`inb`/`outb`), *scrolling*, *hardware cursor*, dan perintah dasar: `help`, `clear`, `about`, dan `reboot`.

### Fixed

* Mengatasi booting yang berhenti di prompt `grub>` setelah memastikan `grub.cfg` ikut terbungkus ke dalam ISO (`341` → `342` file pada `xorriso`) dan menormalisasi *line ending* bila berasal dari CRLF Windows.

### Verified

* `MyOS berhasil booting!` tampil otomatis di jendela QEMU dan perintah shell dasar berjalan normal.