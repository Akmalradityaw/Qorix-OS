#ifndef ATA_H
#define ATA_H

#define ATA_SECTOR_SIZE 512

int ata_init(void);
int ata_read_sector(unsigned int lba, unsigned char* buffer);
int ata_write_sector(unsigned int lba, const unsigned char* buffer);
int ata_read_sectors(unsigned int lba, unsigned char count, unsigned char* buf);
int ata_write_sectors(unsigned int lba, unsigned char count, const unsigned char* buf);

#endif
