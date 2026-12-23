# Kebijakan Keamanan

## Cakupan Proyek

**Qorix** adalah sistem operasi edukasi dan portofolio *bare-metal* x86 32-bit yang dirancang untuk dijalankan di emulator **QEMU**, bukan untuk lingkungan produksi atau mesin yang menyimpan data sensitif.

## Mekanisme Isolasi Saat Ini (`v3.0.0`)

Berikut mekanisme perlindungan dasar yang sudah diterapkan di kernel:

- **Paging supervisor-only:** `kernel_page_dir` memetakan seluruh 16 MB tanpa flag `PAGE_USER`. Slot *page directory* user hanya memberi `PAGE_USER` pada halaman kode (`0x00400000`, maks. 4096 byte) dan `user_stack` (`aligned(4096)`).
- **Validasi pointer syscall:** `is_valid_user_ptr()` dan `copy_user_cstr()` membatasi pointer dari Ring 3 ke rentang `0x00400000` dan `user_stack`.
- **Proteksi file sistem:** flag `FS_FLAG_SYSTEM` pada metadata slot `DiskFS v3` mencegah program Ring 3 menimpa atau menghapus biner bawaan (`hello.bin`, `app.bin`, `note.bin`, `fault.bin`, `calc.bin`).
- **Pengecekan `CS` pada exception handler:** `exception_handler(vector, err_code, cs)` memeriksa `(cs & 3) == 3` agar exception Ring 0 tidak keliru melompat ke `usermode_return()`.
- **Penanganan `#PF`:** pelanggaran akses memori dari Ring 3 menghentikan proses dengan `exit=142` sementara shell Ring 0 tetap berjalan.

## Melaporkan Masalah Keamanan

Jika kamu menemukan bug isolasi Ring 3, potensi *bypass* validasi pointer syscall, atau masalah korupsi `DiskFS`:

1. Buka issue baru melalui **GitHub Issues** menggunakan template laporan bug (atau hubungi maintainer repositori secara langsung jika detailnya sensitif).
2. Sertakan versi Qorix, langkah reproduksi singkat, kode uji (bila ada), serta output serial `COM1` atau tangkapan layar QEMU.

Karena ini proyek pembelajaran, tidak ada jaminan SLA atau program *bug bounty*, namun setiap laporan yang jelas akan ditinjau dan dicatat.
