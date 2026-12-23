#ifndef FS_H
#define FS_H

#define FS_MAX_FILES         32
#define FS_MAX_NAME          32
#define FS_MAX_DATA          16384
#define FS_FLAG_SYSTEM       0x01u

/* Tata letak DiskFS v3 (Mini-FAT) */
#define FS_VERSION          3u
#define FS_FAT_LBA          35u
#define FS_FAT_SECTORS      2u
#define FS_DATA_START_LBA   37u
#define FS_TOTAL_BLOCKS     512u
#define FAT_FREE            0x0000u
#define FAT_EOC             0xFFFFu

void fs_init(void);
void fs_list(void);
int fs_touch(const char* name);
int fs_write(const char* name, const char* content);
int fs_write_bin(const char* name, const unsigned char* data, unsigned int size);
int fs_read_bin(const char* name, unsigned char* out_buf, unsigned int max_size);
int fs_cat(const char* name);
int fs_rm(const char* name);
int fs_sync(void);
int fs_load(void);
int fs_set_flags(const char* name, unsigned int flags);
unsigned int fs_get_flags(const char* name);
/* Isi out[][] dengan nama file yang diawali prefix; return jumlah (maks max) */
int fs_prefix_list(const char* prefix, char out[][FS_MAX_NAME], int max);

#endif
