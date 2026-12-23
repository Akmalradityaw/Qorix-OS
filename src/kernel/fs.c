#include "fs.h"
#include "memory.h"
#include "vga.h"
#include "ata.h"
#include "serial.h"

#define FS_SUPER_LBA   2u
#define FS_META_LBA    3u
#define FS_MAGIC       0x4D594F53u /* "MYOS" - dipertahankan untuk identitas magic */

struct fs_superblock {
    unsigned int magic;
    unsigned int version;
    unsigned char pad[ATA_SECTOR_SIZE - 8];
} __attribute__((packed));

/* first_block: indeks blok relatif 0..511, FAT_EOC (0xFFFF) = kosong / 0 byte */
struct fs_disk_meta {
    unsigned int used;
    unsigned int size;
    char name[FS_MAX_NAME];
    unsigned int flags;
    unsigned short first_block;
    unsigned char pad[ATA_SECTOR_SIZE - 14 - FS_MAX_NAME];
} __attribute__((packed));

struct fs_file {
    int used;
    unsigned int flags;
    char name[FS_MAX_NAME];
    char* data;
    unsigned int size;
    unsigned short first_block;
};

static struct fs_file files[FS_MAX_FILES];
static unsigned char sector_buf[ATA_SECTOR_SIZE];
static unsigned short fat_table[FS_TOTAL_BLOCKS];

static unsigned int str_len(const char* s) {
    unsigned int len = 0;
    while (s[len] != '\0') len++;
    return len;
}

static int str_eq(const char* a, const char* b) {
    while (*a && *b) {
        if (*a != *b) return 0;
        a++;
        b++;
    }
    return *a == *b;
}

static void str_copy_n(char* dst, const char* src, unsigned int max_len) {
    unsigned int i = 0;
    while (i + 1 < max_len && src[i] != '\0') {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static void mem_zero(void* ptr, unsigned int len) {
    unsigned char* p = (unsigned char*)ptr;
    for (unsigned int i = 0; i < len; i++) p[i] = 0;
}

/* shortcut: penulisan tak atomik — power loss di tengah fs_write_bin bisa membuat meta, FAT, dan data tidak konsisten (tak ada journal/fsck); upgrade path: urutan tulis data -> FAT -> meta dengan checksum, atau fsck saat boot */
static int fat_load(void) {
    return ata_read_sectors(FS_FAT_LBA, FS_FAT_SECTORS, (unsigned char*)fat_table);
}

static int fat_save(void) {
    return ata_write_sectors(FS_FAT_LBA, FS_FAT_SECTORS, (const unsigned char*)fat_table);
}

static unsigned short fat_alloc_block(void) {
    for (unsigned int i = 0; i < FS_TOTAL_BLOCKS; i++) {
        if (fat_table[i] == FAT_FREE) {
            fat_table[i] = FAT_EOC;
            return (unsigned short)i;
        }
    }
    return FAT_EOC;
}

static void fat_free_chain(unsigned short start) {
    unsigned int blk = start;
    unsigned int guard = 0;
    while (blk != FAT_EOC && blk < FS_TOTAL_BLOCKS) {
        unsigned int next = fat_table[blk];
        fat_table[blk] = FAT_FREE;
        blk = next;
        if (++guard > FS_TOTAL_BLOCKS) break; /* rantai korup berputar */
    }
}

static int find_file(const char* name) {
    for (int i = 0; i < FS_MAX_FILES; i++) {
        if (files[i].used && str_eq(files[i].name, name)) {
            return i;
        }
    }
    return -1;
}

static int find_free_slot(void) {
    for (int i = 0; i < FS_MAX_FILES; i++) {
        if (!files[i].used) return i;
    }
    return -1;
}

/* Untuk autocomplete Tab shell: daftar nama file yang diawali prefix */
int fs_prefix_list(const char* prefix, char out[][FS_MAX_NAME], int max) {
    int n = 0;
    for (int i = 0; i < FS_MAX_FILES && n < max; i++) {
        if (!files[i].used) continue;
        int ok = 1;
        for (int j = 0; prefix[j] != '\0'; j++) {
            if (files[i].name[j] != prefix[j]) {
                ok = 0;
                break;
            }
        }
        if (ok) str_copy_n(out[n++], files[i].name, FS_MAX_NAME);
    }
    return n;
}

static int save_slot(int idx) {
    struct fs_disk_meta meta;
    mem_zero(&meta, sizeof(meta));

    if (files[idx].used) {
        meta.used = 1;
        meta.size = files[idx].size;
        meta.flags = files[idx].flags;
        meta.first_block = files[idx].first_block;
        str_copy_n(meta.name, files[idx].name, FS_MAX_NAME);
    } else {
        meta.first_block = FAT_EOC;
    }

    /* Data file tidak lagi ditulis di sini — bloknya ditulis fs_write_bin
     * mengikuti rantai FAT (write-through tiap perubahan) */
    return ata_write_sector(FS_META_LBA + (unsigned int)idx,
                            (const unsigned char*)&meta);
}

static int write_superblock(void) {
    struct fs_superblock sb;
    mem_zero(&sb, sizeof(sb));
    sb.magic = FS_MAGIC;
    sb.version = FS_VERSION;
    return ata_write_sector(FS_SUPER_LBA, (const unsigned char*)&sb);
}

int fs_sync(void) {
    if (write_superblock() != 0) return -1;
    for (int i = 0; i < FS_MAX_FILES; i++) {
        if (save_slot(i) != 0) return -2;
    }
    return 0;
}

int fs_load(void) {
    struct fs_superblock sb;
    if (ata_read_sector(FS_SUPER_LBA, (unsigned char*)&sb) != 0) return -1;
    if (sb.magic != FS_MAGIC || sb.version != FS_VERSION) return -2;
    if (fat_load() != 0) return -3;

    for (int i = 0; i < FS_MAX_FILES; i++) {
        if (files[i].data) {
            kfree(files[i].data);
            files[i].data = 0;
        }
        files[i].used = 0;
        files[i].name[0] = '\0';
        files[i].size = 0;
        files[i].flags = 0;
        files[i].first_block = FAT_EOC;

        struct fs_disk_meta meta;
        if (ata_read_sector(FS_META_LBA + (unsigned int)i,
                            (unsigned char*)&meta) != 0) {
            return -4;
        }

        if (!meta.used) continue;

        files[i].used = 1;
        files[i].flags = meta.flags;
        files[i].first_block = meta.first_block;
        meta.name[FS_MAX_NAME - 1] = '\0';
        str_copy_n(files[i].name, meta.name, FS_MAX_NAME);

        unsigned int len = meta.size;
        if (len > FS_MAX_DATA) len = FS_MAX_DATA;
        if (len == 0) continue;

        char* buf = (char*)kmalloc(len + 1);
        if (!buf) return -5;

        /* Ikuti rantai FAT sampai EOC atau 'size' byte tercapai */
        unsigned int blk = meta.first_block;
        unsigned int offset = 0;
        while (offset < len && blk < FS_TOTAL_BLOCKS) {
            if (ata_read_sector(FS_DATA_START_LBA + blk, sector_buf) != 0) {
                kfree(buf);
                return -6;
            }
            unsigned int chunk = len - offset;
            if (chunk > ATA_SECTOR_SIZE) chunk = ATA_SECTOR_SIZE;
            for (unsigned int j = 0; j < chunk; j++) {
                buf[offset + j] = (char)sector_buf[j];
            }
            offset += chunk;
            blk = fat_table[blk];
        }
        if (offset < len) {
            mem_zero(buf + offset, len - offset); /* rantai korup/potong: sisanya nol */
        }
        buf[len] = '\0';
        files[i].data = buf;
        files[i].size = len;
    }
    return 0;
}

void fs_init(void) {
    for (int i = 0; i < FS_MAX_FILES; i++) {
        files[i].used = 0;
        files[i].name[0] = '\0';
        files[i].data = 0;
        files[i].size = 0;
        files[i].flags = 0;
        files[i].first_block = FAT_EOC;
    }

    if (fs_load() == 0) {
        serial_log("FS", "DiskFS v3 (Mini-FAT) dimuat dari disk.img");
    } else {
        serial_log("FS", "Format DiskFS v3 (Mini-FAT) pada disk.img");
        mem_zero(fat_table, sizeof(fat_table));
        fat_save();
        fs_write("readme.txt", "Selamat datang di Qorix v2.2 DiskFS v3 Mini-FAT!");
        fs_sync();
    }
}

void fs_list(void) {
    int count = 0;
    for (int i = 0; i < FS_MAX_FILES; i++) {
        if (files[i].used) {
            vga_print("  ", COLOR_DEFAULT);
            vga_print(files[i].name, COLOR_CYAN);
            vga_print(" (", COLOR_DEFAULT);
            vga_print_uint(files[i].size, COLOR_GREEN);
            vga_print(" bytes)\n", COLOR_DEFAULT);
            count++;
        }
    }
    if (count == 0) {
        vga_print("  (kosong)\n", COLOR_DEFAULT);
    }
}

int fs_touch(const char* name) {
    if (name[0] == '\0') return -1;
    if (find_file(name) >= 0) return 0;

    int slot = find_free_slot();
    if (slot < 0) return -2;

    files[slot].used = 1;
    str_copy_n(files[slot].name, name, FS_MAX_NAME);
    files[slot].data = 0;
    files[slot].size = 0;
    files[slot].flags = 0;
    files[slot].first_block = FAT_EOC;
    save_slot(slot);
    return 0;
}

int fs_write_bin(const char* name, const unsigned char* data, unsigned int size) {
    if (name[0] == '\0' || size > FS_MAX_DATA) return -1;

    int idx = find_file(name);
    if (idx < 0) {
        idx = find_free_slot();
        if (idx < 0) return -2;
        files[idx].used = 1;
        str_copy_n(files[idx].name, name, FS_MAX_NAME);
        files[idx].data = 0;
        files[idx].size = 0;
        files[idx].flags = 0;
        files[idx].first_block = FAT_EOC;
    }

    /* Salin ke RAM dulu — kmalloc gagal berarti belum ada yang disentuh di disk */
    char* buf = 0;
    if (size > 0) {
        buf = (char*)kmalloc(size + 1);
        if (!buf) return -3;
        for (unsigned int i = 0; i < size; i++) {
            buf[i] = (char)data[i];
        }
        buf[size] = '\0';
    }

    /* 1. Bebaskan rantai lama lalu ganti salinan RAM */
    if (files[idx].first_block != FAT_EOC) {
        fat_free_chain(files[idx].first_block);
        files[idx].first_block = FAT_EOC;
    }
    if (files[idx].data) {
        kfree(files[idx].data);
    }
    files[idx].data = buf;
    files[idx].size = size;

    /* 2. Alokasi rantai baru, tautkan, tulis tiap blok ke area data */
    unsigned int prev = FAT_EOC;
    unsigned int need = (size + ATA_SECTOR_SIZE - 1) / ATA_SECTOR_SIZE;
    int rc = 0;
    for (unsigned int s = 0; s < need; s++) {
        unsigned int cur = fat_alloc_block();
        if (cur == FAT_EOC) { rc = -4; break; } /* Disk penuh */
        if (prev == FAT_EOC) {
            files[idx].first_block = (unsigned short)cur;
        } else {
            fat_table[prev] = (unsigned short)cur;
        }

        mem_zero(sector_buf, ATA_SECTOR_SIZE);
        unsigned int offset = s * ATA_SECTOR_SIZE;
        unsigned int chunk = size - offset;
        if (chunk > ATA_SECTOR_SIZE) chunk = ATA_SECTOR_SIZE;
        for (unsigned int i = 0; i < chunk; i++) {
            sector_buf[i] = (unsigned char)files[idx].data[offset + i];
        }
        if (ata_write_sector(FS_DATA_START_LBA + cur, sector_buf) != 0) {
            rc = -5;
            break;
        }
        prev = cur;
    }

    /* Gagal di tengah: kembalikan ke file kosong yang konsisten (RAM = disk) */
    if (rc != 0) {
        if (files[idx].first_block != FAT_EOC) {
            fat_free_chain(files[idx].first_block);
            files[idx].first_block = FAT_EOC;
        }
        if (files[idx].data) {
            kfree(files[idx].data);
            files[idx].data = 0;
        }
        files[idx].size = 0;
    }

    /* 3. Persist FAT dan metadata */
    fat_save();
    save_slot(idx);
    return rc;
}

int fs_write(const char* name, const char* content) {
    unsigned int len = str_len(content);
    if (len >= FS_MAX_DATA) len = FS_MAX_DATA - 1;
    return fs_write_bin(name, (const unsigned char*)content, len);
}

int fs_read_bin(const char* name, unsigned char* out_buf, unsigned int max_size) {
    int idx = find_file(name);
    if (idx < 0 || !files[idx].data) return -1;

    unsigned int n = files[idx].size;
    if (n > max_size) return -2;

    for (unsigned int i = 0; i < n; i++) {
        out_buf[i] = (unsigned char)files[idx].data[i];
    }
    return (int)n;
}

int fs_cat(const char* name) {
    int idx = find_file(name);
    if (idx < 0) return -1;

    if (files[idx].data) {
        vga_print(files[idx].data, COLOR_DEFAULT);
    }
    vga_putchar('\n', COLOR_DEFAULT);
    return 0;
}

int fs_rm(const char* name) {
    int idx = find_file(name);
    if (idx < 0) return -1;

    fat_free_chain(files[idx].first_block);
    fat_save();

    if (files[idx].data) {
        kfree(files[idx].data);
        files[idx].data = 0;
    }
    files[idx].used = 0;
    files[idx].name[0] = '\0';
    files[idx].size = 0;
    files[idx].flags = 0;
    files[idx].first_block = FAT_EOC;
    save_slot(idx);
    return 0;
}

int fs_set_flags(const char* name, unsigned int flags) {
    int idx = find_file(name);
    if (idx < 0) return -1;
    files[idx].flags = flags;
    save_slot(idx);
    return 0;
}

unsigned int fs_get_flags(const char* name) {
    int idx = find_file(name);
    if (idx < 0) return 0;
    return files[idx].flags;
}
