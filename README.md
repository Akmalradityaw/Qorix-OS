# Qorix

> Bagian dari ekosistem **Hexaverse Technology**.

Sistem operasi *bare-metal* x86 32-bit yang dibangun dari nol menggunakan **C (*freestanding*)** dan **Assembly (NASM)**, dijalankan di atas **GRUB (Multiboot)** dan **QEMU**.

Proyek ini dikembangkan secara bertahap dari kernel sederhana yang mencetak teks ke VGA (`v0.1.0`) hingga memiliki *preemptive multitasking*, *isolated page directory* per slot untuk Ring 3, *system call* interaktif & file yang sudah diperkeras (*hardened*), *Page Fault* & *generic exception handler* dengan pengecekan `CS`, *DiskFS v3* Mini-FAT alokasi dinamis, pintasan keyboard `Ctrl+C`/`Ctrl+L`/`Ctrl+D`, sunting baris tengah + autocomplete `Tab`, format biner berheader **`QRX1`** dengan argumen `exec` (`SYS_GETARGS`), serta utilitas Ring 3 `calc.bin` (`v3.0.0` — banner: `Qorix v3.0.0 (Stable Portfolio Release)`).

---

## Daftar Isi

* [Fitur Utama](#fitur-utama)
* [Persiapan Lingkungan](#persiapan-lingkungan)
* [Instalasi Toolchain & Setup Project](#instalasi-toolchain--setup-project)
* [Struktur Proyek](#struktur-proyek)
* [Tata Letak Memori, Port & Disk](#tata-letak-memori-port--disk)
* [Cara Build & Menjalankan](#cara-build--menjalankan)
* [Diagram Alur Build & Run](#diagram-alur-build--run)
* [Data Build & Log Boot Aktual](#data-build--log-boot-aktual)
* [Demo & Tangkapan Layar](#demo--tangkapan-layar)
* [Daftar Perintah Shell](#daftar-perintah-shell)
* [Matriks Uji Coba](#matriks-uji-coba)
* [System Call (`int 0x80`)](#system-call-int-0x80)
* [Troubleshooting Umum](#troubleshooting-umum)
* [Rekomendasi `.gitignore`](#rekomendasi-gitignore)
* [Roadmap Selanjutnya](#roadmap-selanjutnya)
* [Lisensi & Kontribusi](#lisensi--kontribusi)
* [Referensi Belajar](#referensi-belajar)

---

## Fitur Utama

* **Bootloader & Kernel:** GRUB Multiboot (`0x1BADB002`) ke kernel 32-bit *freestanding* (tanpa *standard library*).
* **Display Driver:** VGA text mode (`80x25`, `0xB8000`) dengan dukungan warna, *scrolling* otomatis, dan *hardware cursor*.
* **Proteksi & Interrupt:** GDT (6 entri termasuk Ring 3 & TSS), IDT (256 entri), *remapping* PIC, IRQ0 (PIT **100 Hz**), IRQ1 (PS/2 keyboard dengan *ring buffer*), IRQ4 (serial RX), **`#PF` Page Fault handler** (INT 14, baca `CR2`), serta **Generic Exception Handler** untuk seluruh vektor CPU `0–31` dengan pengecekan register `CS` (membedakan Ring 0 vs Ring 3).
* **Input & Shell Interaktif:** Mendukung **Shift**, **Caps Lock**, simbol, riwayat 10 perintah terakhir (**Panah Atas / Bawah**), **sunting baris tengah** (Left/Right, Home/End, Delete, sisip di posisi kursor), **autocomplete `Tab`** (perintah & nama file), serta pintasan **`Ctrl+C`** (batal baris), **`Ctrl+L`** (bersihkan layar), dan **`Ctrl+D`** (EOF pada baris kosong).
* **Manajemen Memori:** *Free-list heap allocator* 1 MB (`kmalloc`/`kfree`) dengan *alignment* 8 byte, *splitting*, dan *coalescing*, serta **Paging x86** (*identity mapping* 16 MB supervisor-only) dengan **pool 4 slot page directory terisolasi** (`MAX_USER_SPACES`) untuk program Ring 3.
* **Multitasking:** *Preemptive round-robin scheduler* berbasis *timer* IRQ0 (**100 Hz**, *time slice* 2 *tick* = 20 ms), *stack* 4 KB per tugas, **pemuatan `CR3` per task**, `tss.esp0` per task, dan *wait-queue* input agar task yang menunggu keyboard tidak menahan CPU.
* **User Mode & Syscall:** Pemisahan **Ring 0 (Kernel)** dan **Ring 3 (User)** melalui TSS, **12 system call** `int 0x80` (`DPL = 3`) termasuk I/O interaktif, operasi file, dan pembacaan argumen (`SYS_GETARGS`), **validasi pointer user**, proteksi file sistem bawaan via flag `FS_FLAG_SYSTEM`, serta pelaporan *exit code*.
* **Serial Logging:** Driver UART 16550 (`COM1` / `0x3F8`, 38400 baud, 8N1) dengan **RX interrupt (IRQ4)** yang mengirim log *boot* dan *shell* ke terminal host.
* **Penyimpanan Persisten:** Driver disk **ATA/IDE PIO (28-bit LBA)** dengan *timeout* per status, dan **DiskFS v3 (Mini-FAT)** — alokasi blok dinamis per file lewat tabel FAT 512 entri (hingga 16 KB/file, 32 file, persisten di `disk.img`). `FS_MAGIC 0x4D594F53` (`"MYOS"`) sengaja tidak diubah agar identitas superblock tetap konsisten; `FS_VERSION = 3`.
* **User Binary Loader:** Perintah `exec <nama> [arg...]` memuat file biner dari `DiskFS` (*binary-safe*) ke `0x00400000` dan mengeksekusinya di Ring 3 dengan *isolated page directory*. Mendukung **header `QRX1`** (magic, offset entry, ukuran kode, ukuran BSS) dengan *fallback* ke biner flat lama, serta meneruskan argumen ke program lewat `SYS_GETARGS`. Biner bawaan terproteksi: `hello.bin`, `app.bin`, `note.bin`, `fault.bin`, dan `calc.bin`.

---

## Persiapan Lingkungan

Proyek ini sangat ringan dan berjalan lancar pada laptop kelas kerja standar. Sebagai referensi lingkungan pengujian yang digunakan:

* **OS Host:** Windows 10 Pro 64-bit
* **CPU:** Intel Core i5-7300U (2C/4T) — aktifkan Virtualization (VT-x) di BIOS bila diperlukan
* **RAM:** 8 GB (dengan pembatasan RAM WSL2 agar laptop tetap responsif)
* **Lingkungan Build:** **WSL2 dengan Debian GNU/Linux** (disarankan dibanding memakai compiler Windows seperti MinGW, karena OS dev membutuhkan format ELF dan perkakas GRUB Linux)
* **Editor:** Zed (atau editor lain yang mendukung akses path WSL)

> **Catatan:** Jangan gunakan distro internal `docker-desktop` untuk *development*. Pasang distro Linux terpisah seperti **Debian**.

---

## Instalasi Toolchain & Setup Project

### 1. Pasang Debian di WSL2 (jalankan di PowerShell Windows)

```powershell
wsl --install -d Debian
```

Ikuti petunjuk di layar untuk membuat username dan password Linux (gunakan huruf kecil tanpa diawali angka).

### 2. Batasi Pemakaian RAM WSL2 (Opsional, disarankan untuk RAM 8 GB)

Buat file `C:\Users\<username-windows>\.wslconfig` (pastikan **tanpa** ekstensi `.txt`), lalu isi:

```ini
[wsl2]
memory=2GB
processors=2
```

Atau buat langsung melalui PowerShell:

```powershell
Set-Content -Path "$env:USERPROFILE\.wslconfig" -Value "[wsl2]`nmemory=2GB`nprocessors=2"
```

Matikan WSL dari PowerShell agar konfigurasi aktif:

```powershell
wsl --shutdown
```

### 3. Pasang Paket Toolchain di Dalam Debian

Masuk kembali ke Debian:

```powershell
wsl -d Debian
```

Lalu pasang seluruh *build tool*, *assembler*, *bootloader generator*, dan emulator:

```bash
sudo apt update && sudo apt install -y nasm gcc binutils grub-pc-bin grub-common xorriso qemu-system-x86 make
```

> Jika saat kompilasi `-m32` muncul error terkait `stubs-32.h`, pasang paket multilib:
>
> ```bash
> sudo apt install -y gcc-multilib
> ```

### 4. Buat Folder Proyek & Buka di Zed

Di dalam terminal Debian:

```bash
mkdir -p ~/myos/iso/boot/grub
mkdir -p ~/myos/src/boot ~/myos/src/include ~/myos/src/kernel ~/myos/src/drivers ~/myos/src/user
cd ~/myos
```

Untuk membuka folder proyek dari **Zed** di Windows:

1. Tekan `Ctrl + O` (**File → Open Folder**).
2. Masukkan path WSL berikut di *address bar*:

   ```text
   \\wsl.localhost\Debian\home\<username-debian>\myos
   ```

   *(Ganti `<username-debian>` dengan username Linux kamu. Jika gagal, gunakan `\\wsl$\Debian\...`.)*

Alternatif cepat dari terminal Debian:

```bash
explorer.exe .
```

---

## Struktur Proyek

```text
myos/
├── build/                 # Hasil kompilasi (.o, *.bin)
├── iso/
│   └── boot/
│       ├── grub/
│       │   └── grub.cfg   # Konfigurasi menu boot GRUB
│       └── kernel.bin     # Salinan kernel untuk ISO
├── src/
│   ├── boot/
│   │   ├── boot.asm       # Multiboot header, stack awal, entry point
│   │   ├── tables.asm     # Flush GDT/IDT/TSS, stub IRQ/syscall, Ring 3 switch
│   │   ├── switch.asm     # Legacy context switch (v0.6 cooperative)
│   │   └── user_prog.asm  # Embedding hello/app/note/fault/calc.bin via incbin
│   ├── drivers/
│   │   ├── ata.c          # Driver disk ATA/IDE PIO 28-bit LBA (+ timeout)
│   │   ├── keyboard.c     # Driver PS/2 keyboard (IRQ1, Shift/Caps, Ctrl+C/L/D, tabel extended 0xE0)
│   │   ├── serial.c       # Driver UART 16550 COM1 (logging, TX + RX IRQ4)
│   │   └── vga.c          # Driver VGA text mode 80x25
│   ├── include/
│   │   ├── ata.h
│   │   ├── fs.h
│   │   ├── io.h           # Inline port I/O (inb/outb, inw/outw, io_wait)
│   │   ├── keyboard.h     # KEY_UP..KEY_DELETE (0x80..0x86)
│   │   ├── memory.h
│   │   ├── paging.h
│   │   ├── serial.h
│   │   ├── syscall.h      # SYS 1..12 + struct qrx_header
│   │   ├── tables.h
│   │   ├── task.h
│   │   └── vga.h
│   ├── kernel/
│   │   ├── fs.c           # DiskFS v3 Mini-FAT (alokasi rantai dinamis) + helper binary-safe
│   │   ├── kernel.c       # Inisialisasi kernel & shell interaktif (sunting baris, Tab, riwayat)
│   │   ├── memory.c       # Free-list heap allocator (kmalloc/kfree)
│   │   ├── paging.c       # kernel_page_dir + pool 4 slot page directory user (16 MB)
│   │   ├── syscall.c      # Handler int 0x80 (12 syscall), hardening, loader QRX1 (exec)
│   │   ├── tables.c       # Setup GDT, TSS (esp0 per task), IDT, PIC, #PF & generic exception handler
│   │   └── task.c         # Preemptive round-robin scheduler + wait-queue input
│   └── user/
│       ├── hello.asm      # Program demo Ring 3 position-independent
│       ├── app.asm        # Aplikasi interaktif Ring 3 (SYS_GETCHAR/READ/PUTCHAR)
│       ├── note.asm       # Mini-aplikasi penulis catatan Ring 3 (file syscalls)
│       ├── fault.asm      # Program uji isolasi (menulis VGA 0xB8000 -> #PF)
│       └── calc.asm       # Utilitas kalkulator QRX1 (SYS_GETARGS, + - * /)
├── .github/
│   ├── ISSUE_TEMPLATE/
│   │   ├── bug_report.md  # Template laporan bug & crash
│   │   └── feature_request.md # Template usulan fitur
│   └── workflows/
│       └── build.yml      # CI build check (kernel.bin, qorix.iso, 5 biner)
├── .gitignore             # Mengecualikan artefak build & disk.img
├── CODE_OF_CONDUCT.md     # Kode etik kontributor
├── CONTRIBUTING.md        # Panduan build, uji, dan konvensi commit
├── LICENSE                # Lisensi MIT (Akmal Raditya Wijaya / Hexaverse Technology)
├── SECURITY.md            # Cakupan keamanan & pelaporan bug isolasi
├── disk.img               # Disk image virtual 1 MB (dibuat otomatis)
├── linker.ld              # Linker script kernel (dimuat di 1 MB)
├── Makefile               # Otomasi build, ISO, disk image, dan QEMU
├── qorix.iso              # File ISO bootable hasil grub-mkrescue
├── ARCHITECTURE.md        # Dokumen arsitektur internal
├── CHANGELOG.md           # Riwayat perubahan v0.1.0 - v3.0.0
└── README.md              # Dokumentasi ini
```

> Pastikan indentasi perintah di dalam `Makefile` selalu menggunakan karakter **Tab**, bukan spasi.

> **Catatan nama folder:** Rujukan path `myos/` (mis. `~/myos` dan struktur di atas) mengikuti nama folder kerja saat ini; nama repo/folder boleh disesuaikan menjadi `qorix` bila di-*rename* — sesuaikan juga seluruh rujukan path-nya.

---

## Tata Letak Memori, Port & Disk

### Memori & Hardware

| Area / Port | Alamat | Keterangan |
| :--- | :--- | :--- |
| VGA Text Buffer | `0xB8000` | Buffer layar teks `80 x 25` |
| Kernel Load Address | `0x00100000` (1 MB) | Ditentukan oleh `linker.ld` |
| Heap Kernel | `kernel_end` (align 4 KB) | Ukuran 1 MB (`kmalloc` / `kfree`) |
| User Program Load Address | `0x00400000` (4 MB) | Lokasi pemuatan biner `exec` di Ring 3 |
| Paging Identity Map | `0x00000000` – `0x00FFFFFF` | 16 MB supervisor-only di `kernel_page_dir`; slot page directory user hanya memberi `PAGE_USER` pada halaman kode (`0x00400000`, maks 4096 byte) & `user_stack` |
| PS/2 Keyboard | `0x60` (data), `0x64` (status/cmd) | IRQ1 + perintah reset CPU (`0xFE`) |
| PIC (Master / Slave) | `0x20`/`0x21`, `0xA0`/`0xA1` | Di-remap ke vektor `32..47` |
| Serial COM1 (UART) | `0x3F8` | 38400 baud, format 8N1, FIFO aktif |
| ATA Primary Master | `0x1F0` – `0x1F7` | Mode PIO 28-bit LBA |

### Tata Letak `disk.img` (1 MB / 2048 Sektor)

| Sektor (LBA) | Isi | Keterangan |
| :--- | :--- | :--- |
| `0` | Cadangan | Dibiarkan kosong/bersih |
| `1` | Area uji mentah | Dipakai oleh perintah `diskwrite` dan `diskread` |
| `2` | Superblock `DiskFS v3` | *Magic number* `0x4D594F53` (`"MYOS"`, sengaja tidak diubah), versi `3` |
| `3` – `34` | Metadata `DiskFS v3` | 32 slot file (`used`, `size`, `name[32]`, `flags`, `first_block`, 1 sektor per slot) |
| `35` – `36` | Tabel FAT | 512 entri × 2 byte (`0x0000` = bebas, `0xFFFF` = EOC) |
| `37` – `548` | Area data | 512 blok bebas, dialokasikan per file lewat rantai FAT (beberapa blok per file) |
| `549` – `2047` | Belum digunakan | — |

---

## Cara Build & Menjalankan

Di dalam direktori `~/myos` pada terminal Debian:

```bash
make clean && make run
```

Target `run` akan melakukan:

1. Merakit file Assembly (`NASM`) dan mengompilasi file C (`GCC -m32 -ffreestanding -nostdlib`).
2. Menggabungkan semuanya menjadi `kernel.bin` menggunakan `linker.ld`.
3. Membungkus `kernel.bin` dan `grub.cfg` ke `qorix.iso` lewat `grub-mkrescue`.
4. Membuat `disk.img` berukuran 1 MB apabila belum tersedia.
5. Menjalankan QEMU dengan perintah:

   ```bash
   qemu-system-i386 -cdrom qorix.iso -drive file=disk.img,format=raw,bus=0,unit=0 -m 64M -serial stdio
   ```

Saat QEMU berjalan:

* Log `[BOOT]`, `[GDT]`, `[MEM]`, `[PAGING]`, `[ATA]`, `[FS]`, `[TASK]`, `[IDT]`, dan `[SHELL]` akan muncul langsung di terminal Debian.
* Jika mouse/keyboard terkunci di jendela QEMU, tekan **`Ctrl + Alt + G`** untuk melepasnya.
* Jika GUI WSLg tidak tersedia, jalankan versi terminal dengan menambahkan flag `-curses` pada perintah QEMU.

> Untuk mereset seluruh isi `DiskFS` ke kondisi awal, hapus file `disk.img` lalu jalankan `make run` kembali.

---

## Diagram Alur Build & Run

```mermaid
flowchart LR
    subgraph Src["Source Code"]
        ASM["src/boot/*.asm"]
        C["src/kernel/*.c & src/drivers/*.c"]
        USR["src/user/*.asm"]
    end

    USR -->|"nasm -f bin"| BINS["build/*.bin (5 biner Ring 3)"]
    BINS -->|"incbin via user_prog.asm"| OBJS["build/*.o"]
    ASM -->|"nasm -f elf32"| OBJS
    C -->|"gcc -m32 -ffreestanding"| OBJS
    OBJS -->|"ld -T linker.ld"| KERN["kernel.bin (53.476 B)"]
    KERN -->|"grub-mkrescue"| ISO["qorix.iso (10.412.032 B)"]
    ISO --> QEMU["qemu-system-i386 -m 64M -serial stdio"]
    DISK["disk.img (1 MB, DiskFS v3)"] --> QEMU
    QEMU --> VGA["Layar VGA 80x25 (QEMU)"]
    QEMU --> SER["Terminal Host (COM1 Log)"]
```

## Data Build & Log Boot Aktual

Hasil pengukuran langsung dari build lokal (`ls -l` dan `size kernel.bin` pada `v3.0.0`):

| Artefak | Ukuran | Keterangan |
| :--- | :---: | :--- |
| `kernel.bin` | `53.476` B | File ELF kernel (`.text`: `35.230` B, `.data`: `348` B, `.bss`: `161.028` B, total memori `196.606` B) |
| `qorix.iso` | `10.412.032` B | Image bootable hasil `grub-mkrescue` |
| `disk.img` | `1.048.576` B | Disk virtual 1 MB (`2.048` sektor, DiskFS v3 Mini-FAT) |
| `build/hello.bin` | `78` B | Demo flat position-independent |
| `build/fault.bin` | `103` B | Uji isolasi `#PF` (tulis ke VGA `0xB8000`) |
| `build/calc.bin` | `513` B | Kalkulator berheader `QRX1` (`SYS_GETARGS`) |
| `build/app.bin` | `522` B | Aplikasi interaktif Ring 3 |
| `build/note.bin` | `742` B | Penulis catatan Ring 3 |

Cuplikan output serial **aktual** saat booting tanpa GUI (`timeout 3 qemu-system-i386 -cdrom qorix.iso -drive file=disk.img,format=raw,bus=0,unit=0 -m 64M -display none -serial stdio`):

```text
[BOOT] Qorix v3.0.0 (Stable Portfolio Release) mulai inisialisasi...
[GDT] GDT + TSS aktif
[MEM] Heap 1 MB aktif
[PAGING] Identity map 16 MB aktif (CR0.PG = 1)
[ATA] Primary master disk siap
[FS] DiskFS v3 (Mini-FAT) dimuat dari disk.img
[FS] RamFS siap
[TASK] Scheduler siap
[IDT] IDT + IRQ0/IRQ1/IRQ4 + syscall 0x80 aktif
```

## Demo & Tangkapan Layar

Tangkapan layar dapat disimpan di folder `docs/screenshots/` (belum disertakan di repositori ini). Nama file yang disarankan:

* `docs/screenshots/boot-v3.png`: tampilan banner `Qorix v3.0.0 (Stable Portfolio Release)` dan prompt `qorix>` setelah boot.
* `docs/screenshots/calc-demo.png`: hasil `exec calc.bin 12 + 34`, `exec calc.bin 10 - 25`, dan `exec calc.bin 9 / 0`.
* `docs/screenshots/page-fault-isolation.png`: output `[PAGE FAULT #PF]` saat menjalankan `exec fault.bin` sementara shell tetap responsif.

---

## Daftar Perintah Shell

| Perintah | Deskripsi | Ditambahkan |
| :--- | :--- | :--- |
| `help` | Menampilkan daftar perintah yang tersedia | `v0.1.0` |
| `clear` | Membersihkan layar VGA dan mereset kursor | `v0.1.0` |
| `about` | Menampilkan versi dan ringkasan fitur kernel | `v0.1.0` |
| `reboot` | Melakukan *restart* mesin via *keyboard controller* (`0xFE`) | `v0.1.0` |
| `ticks` | Menampilkan jumlah detak *timer* IRQ0 | `v0.2.0` |
| `mem` | Menampilkan total dan pemakaian heap (`kmalloc`/`kfree`) | `v0.3.0` |
| `ls` | Menampilkan daftar file di `DiskFS` beserta ukurannya | `v0.4.0` |
| `touch <nama>` | Membuat file kosong | `v0.4.0` |
| `write <nama> <isi>` | Menulis teks ke file (otomatis tersimpan ke `disk.img` sejak `v1.1.0`) | `v0.4.0` |
| `cat <nama>` | Membaca dan mencetak isi file | `v0.4.0` |
| `rm <nama>` | Menghapus file dan membebaskan memorinya | `v0.4.0` |
| `paging` | Menampilkan status MMU (`CR0.PG`) dan ukuran *identity map* | `v0.5.0` |
| `sched` | Menjalankan demo dua tugas (`worker_a` & `worker_b`) | `v0.6.0` |
| `ps` | Menampilkan daftar tugas beserta statusnya (`READY` / `DONE`) | `v0.6.0` |
| `usermode` | Menjalankan `hello.bin` dari `DiskFS` di Ring 3 (demo syscall, `exit=0`) | `v0.7.0` |
| `log <pesan>` | Mengirim pesan log ke serial port `COM1` (terminal host) | `v0.9.0` |
| `diskwrite <pesan>` | Menulis teks mentah ke sektor LBA `1` di `disk.img` | `v1.0.0` |
| `diskread` | Membaca teks mentah dari sektor LBA `1` di `disk.img` | `v1.0.0` |
| `sync` | Menyinkronkan ulang seluruh `DiskFS` ke `disk.img` | `v1.1.0` |
| `exec <nama> [arg...]` | Memuat program biner dari `DiskFS` ke `0x00400000` dan menjalankannya di Ring 3; argumen dibaca program lewat `SYS_GETARGS` (`v2.5.0`) | `v1.3.0` |

**Navigasi & Pintasan Keyboard:**

* `Shift` & `Caps Lock`: Huruf kapital dan simbol.
* `Panah Atas` / `Panah Bawah`: Memanggil riwayat 10 perintah terakhir.
* `Panah Kiri` / `Panah Kanan`, `Home` / `End`: Menggeser kursor sunting di tengah baris input.
* `Delete`: Menghapus karakter setelah kursor; `Backspace` menghapus sebelum kursor (sisa baris digambar ulang rapi).
* `Tab`: Autocomplete — kata pertama dicocokkan dengan daftar perintah, sesudah spasi pertama dengan nama file di `DiskFS` (1 kecocokan dilengkapi, banyak kecocokan ditampilkan sebagai kandidat).
* `Ctrl+C`: Membatalkan baris input shell saat ini (`^C`) dan menggambar ulang prompt `qorix>`.
* `Ctrl+L`: Membersihkan layar VGA dan menggambar ulang prompt `qorix>`.
* `Ctrl+D`: EOF — pada baris kosong mencetak `(EOF)` dan membuka prompt baru; pada baris terisi diabaikan.

**Program Ring 3 Bawaan (terproteksi dari penimpaan/penghapusan lewat syscall):**

* `hello.bin` (78 bytes) — Demo *position-independent* memanggil `SYS_WRITE` dan `SYS_EXIT`.
* `app.bin` (522 bytes) — Aplikasi interaktif menggunakan `SYS_GETCHAR`, `SYS_CLEAR`, `SYS_READ`, dan `SYS_PUTCHAR`.
* `note.bin` (742 bytes) — Mini-aplikasi penulis catatan menggunakan syscall operasi file (`SYS_WRITE_FILE`, `SYS_RM_FILE`, `SYS_LIST_FILES`).
* `fault.bin` (103 bytes) — Program uji isolasi yang mencoba menulis langsung ke VGA `0xB8000` dari Ring 3 (tertangkap `#PF` sebagai `Err=0x00000007 (Ring 3, Write, Protection)`, `exit=142`).
* `calc.bin` (513 bytes) — Utilitas kalkulator pertama berformat **`QRX1`** (`v3.0.0`): membaca argumen via `SYS_GETARGS`, format `<angka1> <+|-|*|/> <angka2>`, `exit=0` sukses, `exit=1` untuk baris `Usage:` atau pembagian dengan nol.

### Contoh Pengujian Cepat

```text
ls
exec hello.bin
exec app.bin
exec note.bin
exec fault.bin
exec calc.bin 12 + 34
exec calc.bin 10 - 25
exec calc.bin 9 / 0
exec calc.bin
write Catatan.txt Halo DUNIA!
cat Catatan.txt
paging
mem
ticks
sched
ps
usermode
log uji serial dari shell
reboot
```

Setelah `reboot`, jalankan `ls` dan `cat Catatan.txt` untuk memverifikasi persistensi disk.

## Matriks Uji Coba

| Area Uji | Perintah / Aksi | Output yang Diharapkan | Status |
| :--- | :--- | :--- | :--- |
| Boot & inisialisasi | `qemu-system-i386 ... -display none -serial stdio` | Log `[BOOT]`, `[GDT]`, `[MEM]`, `[PAGING]`, `[ATA]`, `[FS] DiskFS v3`, `[TASK]`, `[IDT]` muncul lengkap | Terverifikasi otomatis (QEMU headless) |
| Ukuran biner & kernel | `ls -l build/*.bin kernel.bin qorix.iso disk.img` | Seluruh 5 biner Ring 3, `kernel.bin`, `qorix.iso`, dan `disk.img` tersedia | Terverifikasi otomatis |
| Kalkulator `QRX1` (tambah) | `exec calc.bin 12 + 34` | `Hasil: 46`, kembali ke shell dengan `exit=0` | Terverifikasi (manual di QEMU) |
| Kalkulator `QRX1` (kurang) | `exec calc.bin 10 - 25` | `Hasil: -15`, kembali ke shell dengan `exit=0` | Terverifikasi (manual di QEMU) |
| Error `QRX1` | `exec calc.bin 9 / 0` & `exec calc.bin` | Pesan error pembagian nol / `Usage:`, kembali dengan `exit=1` | Terverifikasi (manual di QEMU) |
| Isolasi `#PF` | `exec fault.bin` | `[PAGE FAULT #PF] Addr=0x000B8000 Err=0x00000007 (Ring 3, Write, Protection)`, `exit=142`, shell tetap hidup | Terverifikasi (manual di QEMU) |
| Proteksi file sistem | Dari Ring 3 (`note.bin`) ke `hello.bin` | Ditolak (`Gagal menyimpan file.`, kode `-2` dari `FS_FLAG_SYSTEM`) | Terverifikasi (manual di QEMU) |
| Persistensi DiskFS v3 | Lintas `reboot` (`cat fat_test.txt` & `cat wq_test.txt`) | File dan isinya tetap ada setelah reboot | Terverifikasi (manual di QEMU) |
| Shortcut & edit baris | `Ctrl+C`, `Ctrl+L`, `Ctrl+D`, `Tab`, `Home`/`End`/`Delete`, panah atas/bawah | Baris batal (`^C`), layar bersih, `(EOF)` di baris kosong, autocomplete & riwayat aktif | Terverifikasi (manual di QEMU) |

> **Verifikasi headless otomatis** mencakup boot tanpa GUI untuk menangkap log serial `COM1` dan pengecekan ukuran artefak build (`ls -l`, `size kernel.bin`). **Verifikasi manual di QEMU** mencakup pengujian interaktif langsung di jendela grafis QEMU pada sesi pengembangan `v3.0.0`.

---

## System Call (`int 0x80`)

| Nomor (`EAX`) | Nama | Argumen (`EBX`, `ECX`, `EDX`) | Return (`EAX`) | Deskripsi |
| :---: | :--- | :--- | :--- | :--- |
| `1` | `SYS_WRITE` | `const char* str` | `0` / `-1` | Mencetak string dari ruang user ke layar VGA |
| `2` | `SYS_TICKS` | `0` | Jumlah *tick* | Membaca nilai *timer* IRQ0 |
| `3` | `SYS_EXIT` | `int code` | — | Menyimpan *exit code* dan kembali ke shell Ring 0 |
| `4` | `SYS_GETCHAR` | `0` | Karakter (byte) | Membaca satu tombol keyboard (blokir dengan `hlt` + *wait-queue*; `Ctrl+C` → `exit=130`) |
| `5` | `SYS_CLEAR` | `0` | `0` | Membersihkan layar VGA |
| `6` | `SYS_READ` | `name`, `out_buf`, `max_size` | Byte terbaca / `< 0` | Membaca isi file dari `DiskFS` ke buffer user |
| `7` | `SYS_PUTCHAR` | `char c` | `0` | Mencetak satu karakter ke layar VGA |
| `8` | `SYS_WRITE_FILE` | `name`, `data`, `size` | `0` / `-1` / `-2` | Menulis file ke `DiskFS` (`-2` jika file terproteksi) |
| `9` | `SYS_RM_FILE` | `name` | `0` / `-1` / `-2` | Menghapus file dari `DiskFS` (`-2` jika file terproteksi) |
| `10` | `SYS_LIST_FILES` | `0` | `0` | Menampilkan daftar file di `DiskFS` |
| `11` | `SYS_TRY_GETCHAR` | `0` | Karakter / `-1` | Pembacaan keyboard non-blocking (`v2.1.0`) |
| `12` | `SYS_GETARGS` | `dst`, `max_len` | Panjang argumen / `-1` | Menyalin string argumen `exec` ke buffer Ring 3 (`v2.5.0`, divalidasi `is_valid_user_ptr`) |

---

## Troubleshooting Umum

* **Jatuh ke prompt `grub>` saat boot:** Pastikan file berada tepat di `iso/boot/grub/grub.cfg` (bukan `.txt`) dan tidak memakai *line ending* CRLF Windows:

  ```bash
  sed -i 's/\r$//' iso/boot/grub/grub.cfg
  make run
  ```
* **Error `bash: wsl: command not found`:** Perintah `wsl` (seperti `wsl --shutdown`) harus dijalankan di **PowerShell/CMD Windows**, bukan di dalam terminal Debian. Keluar dulu dengan perintah `exit`.
* **Error `stubs-32.h: No such file or directory` saat `make`:** Pasang library 32-bit Debian dengan `sudo apt install -y gcc-multilib`.
* **Menu `help` tidak sesuai saat menambah perintah baru:** Periksa daftar string di `execute_command()` serta `cmd_list` untuk autocomplete `Tab` pada `src/kernel/kernel.c` agar keduanya selalu sinkron.
* **`diskread` tidak menyimpan data antar run:** Pastikan target `clean` di `Makefile` tidak menghapus `disk.img`.

---

## Rekomendasi `.gitignore`

```gitignore
build/
kernel.bin
qorix.iso
disk.img
iso/boot/kernel.bin
*.o
```

---

## Roadmap Selanjutnya

Pencapaian sampai `v3.0.0` (termasuk isolasi PD per slot, pengecekan `CS`, DiskFS v3, wait-queue, tabel keyboard lengkap, `QRX1` + `SYS_GETARGS`, dan `calc.bin`) tercatat di `CHANGELOG.md`. Yang masih tersisa sengaja **tidak** dikerjakan pada rilis stabil ini:

* **Relokasi biner & eksekusi sebagai task:** header `QRX1` kini tanpa tabel relokasi (biner tetap hanya muat di `0x00400000`), dan shell masih terblokir selama program berjalan. *Upgrade path:* tabel relokasi + penjadwalan program sebagai task.
* **ELF Loader:** format biner standar ELF (kini flat binary + header `QRX1` sederhana).
* **`argv`/`argc` terstruktur:** `SYS_GETARGS` baru mengembalikan satu string datar; program harus mem-parse sendiri.
* **Sinyal `Ctrl+C` untuk program *busy-loop*:** hanya program yang memanggil `SYS_GETCHAR`/`SYS_TRY_GETCHAR` yang bisa dibatalkan.
* **Panic Ring 0 dengan dump register penuh.**

---

## Lisensi & Kontribusi

Proyek ini dirilis di bawah lisensi **MIT**. Lihat [LICENSE](LICENSE) untuk teks lengkapnya (hak cipta 2026 Akmal Raditya Wijaya / Hexaverse Technology).

Dokumen pendukung repositori:

* [CONTRIBUTING.md](CONTRIBUTING.md): prasyarat toolchain, alur build dan verifikasi, serta konvensi commit.
* [SECURITY.md](SECURITY.md): cakupan keamanan, ringkasan isolasi saat ini, dan cara melaporkan bug.
* [CODE_OF_CONDUCT.md](CODE_OF_CONDUCT.md): kode etik kontributor.

---

## Referensi Belajar

* **OSDev Wiki** (`wiki.osdev.org`) — Dokumentasi teknis utama pengembangan OS (x86, Multiboot, GDT/IDT, Paging, ATA PIO).
* **Writing an OS in Rust** (Philipp Oppermann) — Referensi konseptual modern untuk arsitektur *bare-metal*.
* **xv6 (MIT)** — Sistem operasi edukasi ringkas berbasis Unix untuk mempelajari *process*, *paging*, dan *filesystem*.