# Panduan Kontribusi Qorix

Terima kasih sudah tertarik berkontribusi pada **Qorix** (ekosistem **Hexaverse Technology**). Proyek ini adalah sistem operasi *bare-metal* x86 32-bit untuk pembelajaran dan portofolio, jadi setiap perubahan sebaiknya kecil, jelas, dan mudah diverifikasi di QEMU.

## Prasyarat Lingkungan

Gunakan **WSL2 Debian** atau mesin Linux x86/x86_64 dengan paket berikut:

```bash
sudo apt update && sudo apt install -y nasm gcc gcc-multilib binutils grub-pc-bin grub-common xorriso qemu-system-x86 make
```

## Alur Build & Verifikasi

Sebelum membuka Pull Request:

1. Jalankan build bersih dan boot di QEMU:

   ```bash
   make clean && make run
   ```

2. Pastikan tidak ada compiler warning baru (flag `-Wall -Wextra` aktif di `Makefile`).
3. Uji skenario inti sesuai area yang kamu ubah:
   - Boot berhasil sampai prompt `qorix>` dan log serial `[BOOT]`, `[GDT]`, `[MEM]`, `[PAGING]`, `[ATA]`, `[FS]`, `[TASK]`, `[IDT]` muncul lengkap.
   - `exec calc.bin 12 + 34` menghasilkan `Hasil: 46` (`exit=0`) dan `exec calc.bin 9 / 0` kembali dengan `exit=1`.
   - `exec fault.bin` tertangkap `#PF` (`Err=0x00000007`) dengan `exit=142` tanpa mematikan shell.
   - Operasi `DiskFS v3` (`write`, `ls`, `cat`, `rm`) tetap tersimpan setelah `reboot`.
   - Jika mengubah input/shell, uji `Ctrl+C`, `Ctrl+L`, `Ctrl+D`, `Tab`, `Home`, `End`, `Delete`, dan panah riwayat.
4. Untuk perubahan dokumentasi saja, pastikan perintah, angka ukuran, dan signature fungsi cocok dengan kode sumber.

## Konvensi Commit

Gunakan **Conventional Commits**:

- `feat:` fitur baru (misal: `feat: tambah syscall SYS_SLEEP`)
- `fix:` perbaikan bug (misal: `fix: reset hist_idx saat Ctrl+C`)
- `docs:` perubahan dokumentasi
- `refactor:` perapian kode tanpa mengubah perilaku
- `chore:` konfigurasi build, CI, atau perawatan repo

## Prinsip Kode

- Pertahankan struktur modular (`src/boot/`, `src/drivers/`, `src/include/`, `src/kernel/`, `src/user/`).
- Hindari dependensi eksternal dan jaga kode tetap *freestanding* tanpa *standard library*.
- Jika menambahkan jalan pintas (*trade-off*) yang disengaja, beri komentar `shortcut: <batasan>, <upgrade path>`.
- Jangan ikut meng-commit artefak build (`build/`, `kernel.bin`, `qorix.iso`, `disk.img`, `iso/boot/kernel.bin`).
