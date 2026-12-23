# Arsitektur Sistem — Qorix (v3.0.0)

Dokumen ini menjelaskan rancangan internal, alur eksekusi, peta memori, manajemen *hardware*, serta kompromi desain pada **Qorix v3.0.0** (`Qorix v3.0.0 (Stable Portfolio Release)`, kernel *bare-metal* x86 32-bit, bagian dari ekosistem **Hexaverse Technology**).

---

## Daftar Isi

* [Gambaran Umum Arsitektur](#gambaran-umum-arsitektur)
* [Alur Boot & Urutan Inisialisasi](#alur-boot--urutan-inisialisasi)
* [Peta Memori Fisik & Virtual](#peta-memori-fisik--virtual)
* [Proteksi CPU: GDT, TSS, & Paging](#proteksi-cpu-gdt-tss--paging)
* [Penanganan Interrupt & PIC](#penanganan-interrupt--pic)
* [Manajemen Memori (Kernel Heap)](#manajemen-memori-kernel-heap)
* [Preemptive Multitasking & Context Switching](#preemptive-multitasking--context-switching)
* [User Mode (Ring 3), System Call, & Binary Loader](#user-mode-ring-3-system-call--binary-loader)
* [Subsistem Penyimpanan: ATA PIO & DiskFS](#subsistem-penyimpanan-ata-pio--diskfs)
* [Driver Periferal (VGA, Keyboard, Serial)](#driver-periferal-vga-keyboard-serial)
* [Batasan Desain Saat Ini](#batasan-desain-saat-ini)

---

## Gambaran Umum Arsitektur

Qorix menganut desain **monolithic kernel** 32-bit *freestanding* (tanpa *standard library*, tanpa *runtime*). Seluruh driver, manajemen memori, penjadwal tugas, dan *filesystem* berjalan di **Ring 0**, sementara program pengguna dieksekusi di **Ring 3** dan berkomunikasi lewat *software interrupt* `int 0x80`.

```text
+-------------------------------------------------------------------+
|                     User Space (Ring 3 / CPL=3)                   |
|   hello.bin, app.bin, note.bin, fault.bin, calc.bin (QRX1) @ 0x00400000 |
+-----------------------+----------------------------------------------+
                              |  int 0x80 (SYS_WRITE..SYS_GETARGS)
+-----------------------------v-------------------------------------+
|                    Kernel Space (Ring 0 / CPL=0)                  |
|  +-----------------------+  +----------------------------------+  |
|  |  Interactive Shell    |  |   Syscall & Flat Binary Loader   |  |
|  |  (kernel.c, Task 0)   |  |   (syscall.c)                    |  |
|  +-----------+-----------+  +----------------+-----------------+  |
|              |                               |                    |
|  +-----------v-------------------------------v-----------------+  |
|  |  Core Subsystems                                            |  |
|  |  - GDT / TSS / IDT / PIC (tables.c, tables.asm)             |  |
|  |  - Heap Allocator (memory.c)                                |  |
|  |  - Paging / MMU (paging.c)                                  |  |
|  |  - Preemptive Scheduler (task.c)                            |  |
|  |  - Persistent DiskFS (fs.c)                                 |  |
|  +-----------+----------------+---------------+----------------+  |
|              |                |               |                   |
|  +-----------v---+  +---------v----+  +-------v-------+  +-----+  |
|  |  VGA Driver   |  | PS/2 Kbd Drv |  | Serial COM1   |  | ATA |  |
|  |  (0xB8000)    |  | (0x60/0x64)  |  | (0x3F8)       |  | PIO |  |
|  +---------------+  +--------------+  +---------------+  +-----+  |
+-------------------------------------------------------------------+
|                Hardware / QEMU (x86 32-bit, 64 MB RAM)            |
+-------------------------------------------------------------------+
```

---

## Alur Boot & Urutan Inisialisasi

Qorix menggunakan **GRUB (Multiboot v1)** sehingga CPU sudah berada di **32-bit Protected Mode** saat memasuki kode kernel (melewati 16-bit Real Mode).

```text
BIOS
  |
  v
GRUB (iso/boot/grub/grub.cfg)
  |-- validasi Multiboot header (magic: 0x1BADB002)
  |-- muat kernel.bin ke 0x00100000 (1 MB) sesuai linker.ld
  v
start (src/boot/boot.asm)
  |-- cli (matikan interrupt)
  |-- mov esp, stack_space (16 KB kernel boot stack di .bss)
  |-- call kernel_main
  v
kernel_main() (src/kernel/kernel.c)
```

Urutan inisialisasi di dalam `kernel_main()` bersifat **kritis** karena beberapa subsistem saling bergantung:

| Urutan | Pemanggilan | Alasan Harus di Posisi Ini |
| :---: | :--- | :--- |
| 1 | `serial_init()` | Mengaktifkan `COM1` paling awal agar seluruh tahap *boot* tercatat ke host. |
| 2 | `gdt_init()` | Mengganti GDT bawaan GRUB dengan GDT 6 entri milik Qorix + memuat **TSS** (`ltr 0x28`). |
| 3 | `memory_init(1 MB)` | Menyiapkan heap `kmalloc`/`kfree` mulai dari `kernel_end` sebelum `DiskFS` dan `task` memakainya. |
| 4 | `paging_init()` | Memuat `CR3` ke `kernel_page_dir` dan mengaktifkan `CR0.PG = 1` (*identity map* 16 MB supervisor-only). |
| 5 | `ata_init()` | Mendeteksi disk Primary Master (`0x1F0`) **sebelum** `fs_init()` membaca superblock. |
| 6 | `fs_init()` | Memuat `DiskFS v3` (Mini-FAT) dari `disk.img` (LBA 2, 3–34, FAT 35–36, data 37–548) atau memformat ulang jika superblock belum valid. |
| 7 | `syscall_install_demo_bin()` | Menyalin `hello.bin`, `app.bin`, `note.bin`, `fault.bin`, dan `calc.bin` (disematkan via `incbin`) ke `DiskFS` menggunakan `fs_write_bin()` + flag `FS_FLAG_SYSTEM`. |
| 8 | `task_init()` | Mendaftarkan Task 0 (`shell`) dan menyalakan `scheduler_ready = 1` **sebelum** IRQ0 diaktifkan. |
| 9 | `idt_init()` | Mengisi IDT (0–31, 32, 33, 36, `0x80`), me-*remap* PIC, menyetel PIT 100 Hz, lalu menjalankan `sti`. |
| 10 | `vga_clear()` & shell loop | Membersihkan layar, menampilkan *banner*, lalu masuk *loop* pembacaan perintah. |

---

## Peta Memori Fisik & Virtual

Setelah `paging_init()` selesai, Qorix menerapkan **identity mapping** untuk 16 MB pertama sehingga alamat virtual sama dengan alamat fisik:

$$
\text{4 Page Table} \times \text{1024 Entri} \times \text{4096 Byte} = 16\text{ MB}
$$

```text
Alamat Virtual = Fisik
0x00FFFFFF +--------------------------------------------+
           |  Ruang Terpetakan (Supervisor-only)        |
0x00400000 +--------------------------------------------+ <-- USER_LOAD_ADDR (4 MB)
           |  Area Pemuatan Biner Ring 3 (exec)        |
           |  (maks. 4096 byte / 1 halaman,            |
           |   header QRX1 opsional + fallback flat,   |
           |   diberi PAGE_USER di slot PD user)       |
           +--------------------------------------------+
           |  Ruang kosong / sisa RAM terpetakan        |
           +--------------------------------------------+ <-- align_4K(kernel_end) + 1 MB
           |  Kernel Heap (1 MB, kmalloc / kfree)       |
           |  (isi file DiskFS, task stack 4 KB, dll.)  |
kernel_end +--------------------------------------------+ <-- align_4K(kernel_end)
           |  .bss   (boot stack 16 KB, kernel PD +     |
           |          pool 4 slot user PD/PT, TSS stack |
           |          4 KB, user_stack 4 KB aligned,    |
           |          data_buf 16 KB, task[], files[],  |
           |          fat_table[512], kb_buf[])         |
           |  .data                                     |
           |  .rodata (hello/app/note/fault/calc.bin)   |
           |  .text  (Multiboot header + kode kernel)   |
0x00100000 +--------------------------------------------+ <-- Load Address (linker.ld)
           |  Area BIOS / Extended Memory               |
0x000B8000 +--------------------------------------------+ <-- VGA Text Buffer (80x25x2 byte)
           |  Real Mode IVT / BDA / Low Memory          |
0x00000000 +--------------------------------------------+
```

**Struktur *section* di `linker.ld`:** Setiap *section* (`.text`, `.rodata`, `.data`, `.bss`) diratakan ke batas **4 KB** (`BLOCK(4K) : ALIGN(4K)`), diakhiri oleh simbol `kernel_end = .;`.

---

## Proteksi CPU: GDT, TSS, & Paging

### Global Descriptor Table (GDT)

Qorix memakai *flat memory model* (semua segmen kode/data memiliki *base* `0x00000000` dan *limit* `0xFFFFFFFF` dengan granularity 4 KB):

| Indeks | Selector | Nama | Access Byte | Granularity | Privilege |
| :---: | :---: | :--- | :---: | :---: | :---: |
| `0` | `0x00` | Null Descriptor | `0x00` | `0x00` | — |
| `1` | `0x08` | Kernel Code | `0x9A` | `0xCF` | Ring 0 (`DPL=0`) |
| `2` | `0x10` | Kernel Data | `0x92` | `0xCF` | Ring 0 (`DPL=0`) |
| `3` | `0x18` (`0x1B`\*) | User Code | `0xFA` | `0xCF` | Ring 3 (`DPL=3`) |
| `4` | `0x20` (`0x23`\*) | User Data | `0xF2` | `0xCF` | Ring 3 (`DPL=3`) |
| `5` | `0x28` | TSS (Task State Segment) | `0x89` | `0x00` | Ring 0 |

*\*Selector dengan bit RPL=3 (`| 0x03`) saat dimuat di Ring 3.*

### Task State Segment (TSS)

TSS hanya diisi dua field utama yang dibutuhkan CPU saat terjadi perpindahan *privilege* dari Ring 3 ke Ring 0 (misalnya ketika `int 0x80` atau `IRQ0` terpanggil saat berada di *user mode*):

* `tss.ss0 = 0x10` (Kernel Data Segment)
* `tss.esp0` — **diset per task** oleh `tss_set_kernel_stack()` di `task_schedule()`: task shell memakai `kernel_tss_stack + 4096` (4 KB), task buatan memakai atas *stack* kernel miliknya sendiri. Ini memastikan interupsi/syscall dari Ring 3 selalu mendarat di *stack* kernel yang benar meski scheduler sedang berganti task.

### Paging & Pool Slot Page Directory (`src/kernel/paging.c`)

Qorix memisahkan satu `kernel_page_dir` statis (*aligned* 4 KB) di `.bss` dengan 4 *Page Table* yang memetakan `0x00000000`–`0x00FFFFFF` (16 MB), plus **pool 4 slot** page directory user (`MAX_USER_SPACES = 4`, masing-masing PD + PT statis):

* **`kernel_page_dir`:** seluruh 16 MB dipetakan *supervisor-only* (`PAGE_PRESENT | PAGE_RW`, **tanpa** `PAGE_USER`).
* **Slot user (`user_page_dirs[slot]` / `user_page_tables[slot]`):** di-reset ke *supervisor-only* setiap kali `paging_setup_user_dir_slot(slot, code_addr, stack_addr)` dipanggil, lalu hanya halaman kode user (halaman yang memuat `0x00400000`, maks 4096 byte) dan halaman `user_stack` (`aligned(4096)`) yang diberi `PAGE_USER`. Halaman `.text` kernel **tidak pernah** lagi di-grant `PAGE_USER` (sejak `v2.5.0` demo hardcoded dihapus).
* **Alokasi:** `paging_alloc_user_space()` / `paging_free_user_space()` dipanggil `syscall_exec_file()` — satu slot dipakai selama program berjalan lalu dibebaskan (termasuk setelah `#PF`), sehingga `exec` tidak bocor slot.
* **`paging_switch_directory(dir_phys)`** mengganti register `CR3` saat masuk/keluar Ring 3 **dan saat scheduler berganti task** (`task_schedule()` memuat `tasks[next].cr3` bila berbeda dari CR3 aktif), serta **`paging_get_kernel_dir()`** dipakai handler `#PF` / exception untuk segera kembali ke ruang kernel sebelum mencetak atau menulis log.

---

## Penanganan Interrupt & PIC

Dual 8259 PIC di-*remap* agar sinyal IRQ hardware tidak bertabrakan dengan CPU exception (vektor `0..31`):

* **PIC Master:** di-*remap* ke vektor `0x20`–`0x27` (`32`–`39`), mask `0xEC` (mengizinkan bit 0 = `IRQ0`, bit 1 = `IRQ1`, dan bit 4 = `IRQ4` serial RX sejak `v2.0.5`).
* **PIC Slave:** di-*remap* ke vektor `0x28`–`0x2F` (`40`–`47`), mask `0xFF` (seluruhnya dimatikan).

### Tabel Vektor IDT Aktif

| Vektor | Tipe / Sumber | Stub Assembly | Flags (`DPL`) | Handler C |
| :---: | :--- | :--- | :---: | :--- |
| `0..13, 15..31` | CPU Exceptions | `isr0..isr31` → `isr_common_stub` | `0x8E` (`0`) | `exception_handler(vector, err_code, cs)` |
| `14` | Page Fault (`#PF`) | `isr_pf_stub` | `0x8E` (`0`) | `page_fault_handler(err_code)` |
| `32` | `IRQ0` (PIT Timer 100 Hz) | `irq0_stub` | `0x8E` (`0`) | `timer_irq_handler(esp)` |
| `33` | `IRQ1` (PS/2 Keyboard) | `irq1_stub` | `0x8E` (`0`) | `keyboard_handler()` |
| `36` | `IRQ4` (Serial RX) | `irq4_stub` | `0x8E` (`0`) | `serial_irq_handler()` |
| `0x80` | Software Syscall | `isr_syscall_stub` | `0xEE` (`3`) | `syscall_handler(num, a1, a2, a3)` |

### Exception & `#PF` Handling

* **Generic Exception (`0..31` selain `14`):** `src/boot/tables.asm` membangkitkan stub memakai makro `ISR_NOERRCODE` dan `ISR_ERRCODE` yang mendorong vektor + *error code* lalu memanggil `isr_common_stub`. `exception_handler(vector, err_code, cs)` di `src/kernel/tables.c` beralih ke `kernel_page_dir`, mencetak nama exception dari `exception_names[32]`, mencatat log serial `EXC`, lalu mengecek `(cs & 3) == 3` (sejak `v2.0.3`): bila dari Ring 3 (selain `#DF` vektor `8` dan `#MC` vektor `18`), proses dihentikan via `usermode_return()` dengan *exit code* `128 + vector`; bila dari Ring 0, kernel masuk panic (`cli; hlt`).
* **Page Fault (`#PF`, vektor `14`):** `isr_pf_stub` memanggil `page_fault_handler(err_code)` yang membaca alamat pemicu dari `CR2`, beralih ke `kernel_page_dir`, menguraikan bit *present* / *write* / *user* pada *error code*, dan mencetak `[PAGE FAULT #PF] Addr=0x... Err=0x...`. Jika berasal dari Ring 3 (`err_code & 0x4`), proses dihentikan dengan `exit = 128 + 14 (142)`; jika dari Ring 0, kernel masuk panic (`cli; hlt`).

---

## Manajemen Memori (Kernel Heap)

Implementasi di `src/kernel/memory.c` menggunakan **singly-linked free list** sederhana tanpa metadata terpisah:

```text
+--------------------+------------------------+--------------------+------------------------+
| struct mem_block   |   Payload (aligned 8)  | struct mem_block   |   Payload kosong...    |
| size | free | next |   <-- pointer return   | size | free | next |                        |
+--------------------+------------------------+--------------------+------------------------+
```

* **Alamat awal:** `((unsigned int)&kernel_end + 4095u) & ~4095u` (selaras 4 KB).
* **Ukuran default:** `1048576` byte (1 MB).
* **Alokasi (`kmalloc`):** *First-fit* dengan pembulatan ke atas kelipatan 8 byte (`(n + 7u) & ~7u`). Jika sisa blok cukup besar (`>= size + sizeof(struct mem_block) + 8`), blok dipecah (*splitting*).
* **Pembebasan (`kfree`):** Menandai `is_free = 1`, lalu melakukan *linear scan* untuk menggabungkan dua blok kosong bersebelahan (*coalescing*).
* **Metrik:** `memory_used()` menjumlahkan `curr->size` (payload saja, belum termasuk *overhead* header `mem_block`) dari seluruh blok yang sedang terpakai.

---

## Preemptive Multitasking & Context Switching

Pada `v0.8.0+`, penjadwalan bersifat **preemptive round-robin** yang dipicu langsung oleh `IRQ0` (PIT **100 Hz** sejak `v2.0.5`) dengan `TIME_SLICE = 2` *tick* (**20 ms**).

### Struktur Tugas (`struct task`)

* Maksimal **8 tugas** (`MAX_TASKS = 8`).
* Task `0` selalu mewakili `shell` utama kernel (menggunakan boot stack).
* Task baru (`1..7`) memperoleh *stack* `4096` byte dari `kmalloc`.
* Status: `TASK_UNUSED (0)`, `TASK_READY (1)`, `TASK_DONE (2)`.
* Field per task: `cr3` (page directory saat task berjalan), `pd_slot` (`-1` untuk kernel task), `kstack_top` (atas *stack* kernel → `tss.esp0`), dan `waiting_input` (1 bila menunggu karakter di `SYS_GETCHAR`).

### Stack Frame Sintetis untuk Task Baru

Agar `irq0_stub` dapat melompat ke task yang belum pernah berjalan dengan instruksi `pop gs/fs/es/ds` + `popa` + `iret`, `task_create()` menyusun *stack* awal persis seperti keadaan *interrupt*:

```text
Alamat Tinggi (stack + 4096)
+---------------------+
| EFLAGS = 0x00000202 |  (IF = 1 agar interrupt tetap aktif)
| CS     = 0x00000008 |  (Kernel Code Segment)
| EIP    = entry      |  (Alamat fungsi tugas)
| EAX    = 0          |  \
| ECX    = 0          |   |
| EDX    = 0          |   |
| EBX    = 0          |   | frame popa
| ESP    = 0          |   | (diabaikan oleh popa)
| EBP    = 0          |   |
| ESI    = 0          |   |
| EDI    = 0          |  /
| DS = 0x10           |  \ frame segmen yang dipop irq0_stub
| ES = 0x10           |   | (Kernel Data — task baru selalu Ring 0)
| FS = 0x10           |   |
| GS = 0x10           |  /
+---------------------+  <-- tasks[slot].esp
Alamat Rendah
```

### Alur Perpindahan Tugas (`irq0_stub`)

```text
IRQ0 terpicu (dari Ring 0 atau Ring 3)
  |-- CPU push EFLAGS, CS, EIP
  |-- pusha (simpan 8 register umum task lama)
  |-- push ds, es, fs, gs (selector bisa milik Ring 3!)
  |-- set ds/es/fs/gs = 0x10 (kerja C selalu di Kernel Data)
  |-- push esp (kirim ESP task lama sebagai argumen ke C)
  |-- call timer_irq_handler(current_esp)
  |       |-- ticks++
  |       |-- outb(0x20, 0x20)  <-- EOI WAJIB dikirim sebelum pindah stack!
  |       |-- task_schedule(current_esp)
  |       |       |-- simpan tasks[current].esp = current_esp
  |       |       |-- slice < 2 tick, task READY, dan tidak waiting_input -> tetap
  |       |       |-- cari task READY berikutnya yang TIDAK waiting_input;
  |       |       |   bila semua penunggu input, tetap di task sekarang
  |       |       |-- muat CR3 task terpilih bila berbeda dari CR3 aktif
  |       |       |-- tss_set_kernel_stack(tasks[next].kstack_top)
  |       |       +-- kembalikan tasks[next].esp
  |-- mov esp, eax (pindah ke stack task terpilih)
  |-- pop gs, fs, es, ds
  |-- popa
  +-- iret (lompat ke EIP task terpilih dengan EFLAGS/CS tersimpan)
```

> **Catatan:** File `src/boot/switch.asm` merupakan peninggalan mekanisme *cooperative multitasking* (`v0.6.0`) dan sudah tidak ditautkan dalam build aktif.

---

## User Mode (Ring 3), System Call, & Binary Loader

### Transisi Ring 0 → Ring 3 → Syscall → Ring 0

```text
[Ring 0] syscall_exec_file("hello.bin")  (juga dipakai perintah usermode, v2.5.0)
   |-- fs_read_bin() menyalin biner ke 0x00400000
   |-- jika 16 byte pertama = magic QRX1: validasi header, hitung entry_addr,
   |   dan zero-fill BSS; jika tidak -> fallback flat (entry = 0x00400000)
   |-- paging_alloc_user_space() -> slot PD user, cr3 task diset SEBELUM switch
   |-- enter_usermode(entry, user_stack + 4096)
   |       |-- push ebp, ebx, esi, edi
   |       |-- simpan ESP ke variabel global kernel_return_esp
   |       |-- set DS/ES/FS/GS = 0x23 (User Data, RPL=3)
   |       |-- push 0x23 (SS), user_stack_top (ESP), EFLAGS|0x200, 0x1B (CS), entry (EIP)
   |       +-- iret  ------------------------------------------------------+
                                                                           |
[Ring 3] Eksekusi kode user (CPL = 3)                                      v
   |-- int 0x80 (EAX = nomor syscall, EBX/ECX/EDX = argumen) --------------+
                                                                           |
[Ring 0] CPU beralih otomatis ke TSS.ss0:TSS.esp0                          v
   |-- isr_syscall_stub
   |       |-- simpan DS, ES, FS, GS dan pusha
   |       |-- push EDX, ECX, EBX, EAX (argumen C)
   |       |-- set DS/ES/FS/GS = 0x10 (Kernel Data)
   |       |-- call syscall_handler(num, a1, a2, a3)
   |       |       |-- validasi pointer via is_in_range() / is_valid_user_ptr() / copy_user_cstr()
   |       |       |-- proteksi file bawaan via is_protected_file() (flag FS_FLAG_SYSTEM)
   |       |       |-- SYS_WRITE (1)..SYS_TRY_GETCHAR (11) + SYS_GETARGS (12)
   |       |       +-- SYS_EXIT  (3): simpan last_exit_code = a1; usermode_return()
   |       |                             |-- pulihkan segmen 0x10 & esp = kernel_return_esp
   |       |                             |-- pop edi, esi, ebx, ebp; sti; ret
   |       |-- tulis return value EAX ke [esp + 28] (slot eax di frame pusha)
   |       |-- popa, pop GS/FS/ES/DS
   |       +-- iret (kembali ke instruksi setelah int 0x80 di Ring 3)
```

### Tabel System Call (`int 0x80`) & Hardening

| No (`EAX`) | Nama | Argumen (`EBX`, `ECX`, `EDX`) | Validasi & Perilaku |
| :---: | :--- | :--- | :--- |
| `1` | `SYS_WRITE` | `str_ptr` | `copy_user_cstr()` ke `msg_buf[256]`, cetak hijau ke VGA |
| `2` | `SYS_TICKS` | `0` | Return `timer_get_ticks()` |
| `3` | `SYS_EXIT` | `exit_code` | Simpan `last_exit_code`, keluar via `usermode_return()` |
| `4` | `SYS_GETCHAR` | `0` | Loop `keyboard_try_getchar()` → tandai `waiting_input` → `sti; hlt; cli`; dibangunkan `task_wake_input()` dari IRQ1; `Ctrl+C` → `exit=130` |
| `5` | `SYS_CLEAR` | `0` | `vga_clear()` |
| `6` | `SYS_READ` | `name`, `out_buf`, `max_size` | `is_valid_user_ptr(out_buf, max_size)` + `fs_read_bin()` |
| `7` | `SYS_PUTCHAR` | `ch` | `vga_putchar((char)ch, COLOR_DEFAULT)` |
| `8` | `SYS_WRITE_FILE` | `name`, `data`, `size` | Tolak jika `is_protected_file()` (`-2`), salin ke `data_buf[16384]` static, `fs_write_bin()` |
| `9` | `SYS_RM_FILE` | `name` | Tolak jika `is_protected_file()` (`-2`), `fs_rm()` |
| `10` | `SYS_LIST_FILES` | `0` | `fs_list()` |
| `11` | `SYS_TRY_GETCHAR` | `0` | `keyboard_try_getchar()` non-blocking; `-1` bila kosong (`v2.1.0`) |
| `12` | `SYS_GETARGS` | `dst`, `max_len` | Salin `exec_args_buf` (diisi shell via `syscall_set_exec_args()`) ke buffer Ring 3, `is_valid_user_ptr(dst, max_len)` (`v2.5.0`) |

* **Validasi Pointer Ring 3:** `is_valid_user_ptr(ptr, len)` hanya mengizinkan rentang `USER_LOAD_ADDR` (`0x00400000`, panjang `USER_MAX_SIZE = 4096`) dan `user_stack` (4 KB, `aligned(4096)`).
* **Proteksi File Sistem:** `is_protected_file()` membaca bit `FS_FLAG_SYSTEM` dari metadata slot `DiskFS` (bukan lagi daftar nama hardcode sejak `v2.0.2`) dan memblokir penimpaan/penghapusan bawaan (`hello.bin`, `app.bin`, `note.bin`, `fault.bin`, `calc.bin`) dari syscall Ring 3 (return `-2`).
* **Exit Code:** `syscall_set_exit_code()` dan `syscall_get_exit_code()` melacak kode keluar terakhir. `exec` mencetak `Program selesai (exit=N), kembali ke shell (Ring 0).`; proses yang dihentikan oleh `#PF` tercatat dengan `exit = 142` (`128 + 14`).

### Binary Loader (`hello.bin`, `app.bin`, `note.bin`, `fault.bin`, `calc.bin`)

* Kelima program di `src/user/*.asm` dikompilasi sebagai *raw flat binary* (`nasm -f bin`) tanpa header ELF.
* **Empat biner lama** (`hello/app/note/fault`) memakai `org 0` + teknik **position-independent** (`call .get_eip; pop ebx; ...`) karena dimuat di `0x00400000`.
* **`calc.bin` (`v3.0.0`) memakai format `QRX1`** dengan `org 0x00400000` (alamat muat tetap) dan header 16 byte di awal file:

```text
Offset  Size  Field        Keterangan
0       4     magic        0x31585251 ("QRX1" little-endian)
4       4     entry_off    Offset entry point dari sesudah header (byte 16)
8       4     code_size    Ukuran kode/data setelah header
12      4     bss_size     Ukuran BSS yang di-nol-kan loader (0 = tanpa BSS)
```

* Loader memvalidasi `magic`, `entry_off < code_size`, dan `16 + code_size <= bytes` (gagal → `Header QRX1 tidak valid.`), lalu `entry_addr = 0x00400000 + 16 + entry_off`. Biner **tanpa** magic diperlakukan flat (fallback) sehingga program lama tetap jalan.
* Pada saat *build*, `src/boot/user_prog.asm` menyematkan kelima biner ke segmen `.rodata` kernel via `incbin`, lalu `syscall_install_demo_bin()` menuliskannya ke `DiskFS` (dengan flag `FS_FLAG_SYSTEM`) saat startup agar bisa dipanggil melalui `exec <nama> [arg...]`.
* **Argumen:** shell memisahkan nama file dari sisa string lalu `syscall_set_exec_args()`; program membacanya lewat `SYS_GETARGS` (contoh: `exec calc.bin 12 + 34`).

### Diagram Alur Uji Eksekusi (`exec calc.bin` & `exec fault.bin`)

```mermaid
sequenceDiagram
    participant Shell as Shell (Ring 0)
    participant Loader as syscall_exec_file
    participant FS as DiskFS v3 (RAM Cache)
    participant MMU as Paging (PD Slot)
    participant User as User Program (Ring 3)

    Shell->>Loader: exec calc.bin 12 + 34
    Loader->>FS: fs_read_bin("calc.bin", 0x00400000)
    FS-->>Loader: 513 bytes (header QRX1 + kode)
    Loader->>MMU: paging_alloc_user_space() + setup slot (0x00400000, user_stack)
    MMU-->>Loader: user CR3
    Loader->>User: enter_usermode(entry, user_stack_top)
    User->>Loader: int 0x80 (SYS_GETARGS)
    Loader-->>User: "12 + 34"
    User->>Loader: int 0x80 (SYS_WRITE "  Hasil: 46\n")
    User->>Loader: int 0x80 (SYS_EXIT 0)
    Loader->>MMU: paging_switch_directory(kernel_cr3) + free slot
    Loader-->>Shell: "Program selesai (exit=0), kembali ke shell (Ring 0)."
```

Untuk jalur error `exec calc.bin 9 / 0` dan `exec calc.bin` (tanpa argumen atau format tidak valid), `calc.asm` melewati perhitungan, mencetak `"  Error: pembagian dengan nol.\n"` atau `"  Usage: exec calc.bin <angka1> <+|-|*|/> <angka2>\n"` lewat `SYS_WRITE`, lalu memanggil `SYS_EXIT` dengan kode `1` (shell mencetak `exit=1` dan membebaskan slot PD seperti biasa).

```mermaid
flowchart LR
    A["exec fault.bin"] --> B["Ring 3 menulis ke VGA 0xB8000"]
    B --> C["CPU memicu #PF (INT 14, Err=0x7)"]
    C --> D["isr_pf_stub -> page_fault_handler"]
    D --> E["Baca CR2 & switch ke kernel_page_dir"]
    E --> F["Cetak #PF, set exit=142, free PD slot"]
    F --> G["usermode_return() -> Shell tetap hidup"]
```

---

## Subsistem Penyimpanan: ATA PIO & DiskFS

### Driver ATA/IDE PIO (`src/drivers/ata.c`)

* **Bus:** Primary Master (`0x1F0`–`0x1F7`), pengalamatan **28-bit LBA** (`0xE0 | ((lba >> 24) & 0x0F)`).
* **Transfer:** 1 sektor (512 byte = 256 × 16-bit *word*) menggunakan `inw`/`outw` berbasis *polling* flag `ATA_SR_BSY (0x80)` dan `ATA_SR_DRQ (0x08)`.
* **Persistensi:** Setiap operasi tulis diikuti perintah `ATA_CMD_FLUSH (0xE7)` dan tunggu `BSY` bersih agar perubahan segera ditulis ke `disk.img`.

### Tata Letak `disk.img` — DiskFS v3 Mini-FAT (1 MB / 2048 Sektor)

```text
LBA 0       : [ Cadangan (kosong) ]
LBA 1       : [ Area uji mentah (perintah diskwrite / diskread) ]
LBA 2       : [ Superblock DiskFS v3 ]
                +-- magic   (4 B) = 0x4D594F53 ("MYOS")
                +-- version (4 B) = 3
                +-- pad   (504 B) = 0x00
LBA 3..34   : [ 32 Slot Metadata File (1 sektor / 512 B per slot) ]
                +-- used       (4 B) = 0 (kosong) atau 1 (terpakai)
                +-- size       (4 B) = panjang data dalam byte (maks. 16384)
                +-- name      (32 B) = nama file null-terminated
                +-- flags      (4 B) = bit FS_FLAG_SYSTEM (0x01) dll.
                +-- first_block (2 B) = indeks blok data pertama (0..511),
                |                        0xFFFF (FAT_EOC) = file kosong
                +-- pad      (468 B) = 0x00
LBA 35..36  : [ Tabel FAT — 512 entri x 2 byte (unsigned short) ]
                +-- 0x0000 (FAT_FREE) = blok bebas
                +-- 0xFFFF (FAT_EOC)  = ujung rantai
                +-- selainnya         = indeks blok berikutnya dalam rantai
LBA 37..548 : [ Area Data — 512 blok x 512 B, alokasi dinamis per file ]
                +-- file idx -> rantai blok mulai dari meta.first_block
                +-- ukuran file bebas (hingga 16384 B / 32 blok berantai)
LBA 549..2047: [ Belum digunakan ]
```

> **Catatan `FS_MAGIC`:** Konstanta on-disk `FS_MAGIC 0x4D594F53` (`"MYOS"`) **sengaja tidak diubah** sejak rebrand ke Qorix. `FS_VERSION` naik ke `2` saat migrasi multi-sektor (`v1.5.0`), lalu ke `3` saat migrasi Mini-FAT (`v2.2.0`) — boot dengan superblock lama memformat ulang otomatis sehingga isi `disk.img` versi sebelumnya ikut terhapus.

Ukuran tiap entri metadata tepat satu sektor:

$$
4 + 4 + 32 + 4 + 2 + 468 = 512\text{ byte}
$$

* **Sinkronisasi:** `DiskFS` menjaga *cache* metadata + *buffer* dinamis (`kmalloc`) di RAM (`files[32]`) beserta tabel FAT di memori (`fat_table[512]`). Setiap mutasi menulis *write-through*: `save_slot(idx)` menulis metadata ke LBA `3 + idx`, `fat_save()` menulis tabel FAT ke LBA `35–36`, dan data mengikuti rantai blok dari `meta.first_block` ke LBA `37 + blok`.
* **Binary-safe I/O:** `fs_write_bin()` dan `fs_read_bin()` menyalin berdasarkan parameter panjang `size` eksplisit sehingga byte `0x00` pada kode mesin tidak memotong data file; pembacaan `cat`/`exec` lewat RAM cache.

---

## Driver Periferal (VGA, Keyboard, Serial)

| Driver | Port / Alamat | Mekanisme & Fitur Utama |
| :--- | :--- | :--- |
| **VGA Text Mode** (`vga.c`) | `0xB8000`, CRTC `0x3D4`/`0x3D5` | Grid `80 x 25` (`unsigned short`: byte rendah ASCII, byte tinggi atribut warna). Mendukung `\n`, `\b`, *scrolling* baris, cetak angka desimal (`vga_print_uint`), dan sinkronisasi kursor *hardware*. |
| **PS/2 Keyboard** (`keyboard.c`) | `0x60` (data), `0x64` (status) | Dipicu `IRQ1`. Melacak `shift_pressed`, `caps_lock`, `ctrl_pressed` (`0x1D`/`0x9D`, termasuk `E0 1D`/`E0 9D`), serta tabel `ext_map[128]` untuk 7 tombol extended `0xE0`: `KEY_UP/DOWN/LEFT/RIGHT/HOME/END/DELETE` (`0x80..0x86`, hanya scancode *make*). `Ctrl+C` → `0x03`, `Ctrl+L` → `0x0C`, `Ctrl+D` → `0x04`; setiap jalur return wajib mengirim EOI `0x20`. Karakter masuk ke *ring buffer* 64 byte lalu `task_wake_input()` membangunkan penunggu `SYS_GETCHAR`; `keyboard_getchar()` menjalankan `hlt` saat buffer kosong. |
| **Serial COM1** (`serial.c`) | `0x3F8` (UART 16550) | Divisor `3` ($\frac{115200}{3} = 38400\text{ baud}$), format 8N1, FIFO `0xC7`, dan *loopback self-test* (`0xAE`). Mengirim `\r\n` untuk setiap newline ke `-serial stdio` QEMU. |

---

## Non-Goal & Batasan Desain (sengaja tidak dikerjakan di `v3.0.0`)

Penyederhanaan berikut **disengaja** dan dicatat langsung di kode sumber sebagai komentar `shortcut:`:

1. **Biner Tanpa Relokasi (`syscall.c`):** header `QRX1` hanya menghitung offset entry — biner tetap hanya muat di satu alamat `0x00400000`, dan shell masih terblokir selama program berjalan (bukan task terpisah). *Upgrade path:* tabel relokasi + eksekusi sebagai task scheduler.
2. **Argumen Datar (`syscall.c`):** `SYS_GETARGS` mengembalikan satu string tanpa `argv`/`argc` — program harus mem-parse sendiri (seperti yang dilakukan `calc.asm`). *Upgrade path:* layout argv di user stack.
3. **`Ctrl+C` Hanya untuk Pemanggil Syscall (`syscall.c`):** program *busy-loop* tanpa `SYS_GETCHAR` tidak bisa dibatalkan. *Upgrade path:* flag sinyal yang dicek di timer IRQ0 / kill per task.
4. **Wake Tanpa Antrean (`task.c`):** `task_wake_input()` membangunkan **semua** penunggu sekaligus — dua task menunggu akan berebut satu karakter. *Upgrade path:* wake per-task + antrian karakter per task.
5. **Tanpa Parser Ekspresi (`calc.asm`):** kalkulator hanya satu operator tanpa kurung/urutan prioritas dan hanya bilangan unsigned (angka negatif di argumen jatuh ke `Usage:`). *Upgrade path:* parser bertanda + evaluator ekspresi bertingkat.
6. **Pembatasan Lainnya:** panic Ring 0 belum mencetak dump register penuh; penulisan FAT belum atomik (bisa parsial bila listrik padam di tengah tulis); shell masih sinkron (perintah berat memblokir prompt); `irq0_stub` dan `task_create()` harus selalu sinkron soal urutan push/pop segmen; tanpa ELF loader (flat binary + `QRX1` saja); tanpa proteksi halaman read-only untuk kode user; vektor `21`/`29` memakai `ISR_NOERRCODE` meski Intel menentukan *error code* (tidak terjangkau di konfigurasi ini).