#include "ata.h"
#include "io.h"

/* shortcut: polling tanpa IRQ — multi-sektor masih loop READ/WRITE 1-sektor per panggilan, LBA 28-bit; upgrade path: perintah SECCOUNT>1 + IRQ/UDMA */

#define ATA_DATA       0x1F0
#define ATA_ERROR      0x1F1
#define ATA_SECCOUNT   0x1F2
#define ATA_LBA_LOW    0x1F3
#define ATA_LBA_MID    0x1F4
#define ATA_LBA_HIGH   0x1F5
#define ATA_DRIVE      0x1F6
#define ATA_STATUS     0x1F7
#define ATA_COMMAND    0x1F7

#define ATA_CMD_READ   0x20
#define ATA_CMD_WRITE  0x30
#define ATA_CMD_FLUSH  0xE7
#define ATA_CMD_ID     0xEC

#define ATA_SR_ERR     0x01
#define ATA_SR_DRQ     0x08
#define ATA_SR_DF      0x20
#define ATA_SR_BSY     0x80

#define ATA_TIMEOUT    100000u

static int ata_present = 0;

static int ata_wait_bsy(void) {
    for (unsigned int i = 0; i < ATA_TIMEOUT; i++) {
        if ((inb(ATA_STATUS) & ATA_SR_BSY) == 0) {
            return 0;
        }
    }
    return -1; /* Timeout */
}

static int ata_wait_drq(void) {
    for (unsigned int i = 0; i < ATA_TIMEOUT; i++) {
        unsigned char status = inb(ATA_STATUS);
        if (status & (ATA_SR_ERR | ATA_SR_DF)) {
            return -2; /* Error / Drive Fault */
        }
        if (!(status & ATA_SR_BSY) && (status & ATA_SR_DRQ)) {
            return 0;
        }
    }
    return -1; /* Timeout */
}

int ata_init(void) {
    outb(ATA_DRIVE, 0xA0);          /* Pilih Primary Master */
    outb(ATA_SECCOUNT, 0);
    outb(ATA_LBA_LOW, 0);
    outb(ATA_LBA_MID, 0);
    outb(ATA_LBA_HIGH, 0);
    outb(ATA_COMMAND, ATA_CMD_ID);  /* IDENTIFY */

    unsigned char status = inb(ATA_STATUS);
    if (status == 0) {
        ata_present = 0;
        return -1;                  /* Drive tidak ada */
    }

    if (ata_wait_bsy() != 0) {
        ata_present = 0;
        return -4;                  /* Drive tidak merespons */
    }
    if (inb(ATA_LBA_MID) != 0 || inb(ATA_LBA_HIGH) != 0) {
        ata_present = 0;
        return -2;                  /* Bukan ATA standar (mis. ATAPI) */
    }

    while (1) {
        status = inb(ATA_STATUS);
        if (status & ATA_SR_ERR) {
            ata_present = 0;
            return -3;
        }
        if (status & ATA_SR_DRQ) break;
    }

    /* Buang 256 word data IDENTIFY */
    for (int i = 0; i < 256; i++) {
        (void)inw(ATA_DATA);
    }

    ata_present = 1;
    return 0;
}

int ata_read_sector(unsigned int lba, unsigned char* buffer) {
    if (!ata_present) return -1;

    if (ata_wait_bsy() != 0) return -1;
    outb(ATA_DRIVE, (unsigned char)(0xE0 | ((lba >> 24) & 0x0F)));
    outb(ATA_SECCOUNT, 1);
    outb(ATA_LBA_LOW,  (unsigned char)(lba & 0xFF));
    outb(ATA_LBA_MID,  (unsigned char)((lba >> 8) & 0xFF));
    outb(ATA_LBA_HIGH, (unsigned char)((lba >> 16) & 0xFF));
    outb(ATA_COMMAND, ATA_CMD_READ);

    if (ata_wait_drq() != 0) return -2;

    unsigned short* ptr = (unsigned short*)buffer;
    for (int i = 0; i < 256; i++) {
        ptr[i] = inw(ATA_DATA);
    }
    return 0;
}

int ata_write_sector(unsigned int lba, const unsigned char* buffer) {
    if (!ata_present) return -1;

    if (ata_wait_bsy() != 0) return -1;
    outb(ATA_DRIVE, (unsigned char)(0xE0 | ((lba >> 24) & 0x0F)));
    outb(ATA_SECCOUNT, 1);
    outb(ATA_LBA_LOW,  (unsigned char)(lba & 0xFF));
    outb(ATA_LBA_MID,  (unsigned char)((lba >> 8) & 0xFF));
    outb(ATA_LBA_HIGH, (unsigned char)((lba >> 16) & 0xFF));
    outb(ATA_COMMAND, ATA_CMD_WRITE);

    if (ata_wait_drq() != 0) return -2;

    const unsigned short* ptr = (const unsigned short*)buffer;
    for (int i = 0; i < 256; i++) {
        outw(ATA_DATA, ptr[i]);
    }

    outb(ATA_COMMAND, ATA_CMD_FLUSH);
    if (ata_wait_bsy() != 0) return -1;
    return 0;
}

int ata_read_sectors(unsigned int lba, unsigned char count, unsigned char* buf) {
    if (count == 0 || !buf) return -1;
    for (unsigned char s = 0; s < count; s++) {
        if (ata_read_sector(lba + s, buf + ((unsigned int)s * ATA_SECTOR_SIZE)) != 0) {
            return -1;
        }
    }
    return 0;
}

int ata_write_sectors(unsigned int lba, unsigned char count, const unsigned char* buf) {
    if (count == 0 || !buf) return -1;
    for (unsigned char s = 0; s < count; s++) {
        if (ata_write_sector(lba + s, buf + ((unsigned int)s * ATA_SECTOR_SIZE)) != 0) {
            return -1;
        }
    }
    return 0;
}
