/*
 * zwOS - kernel/ata.h
 * Header driver ATA.
 */

#ifndef ZWOS_ATA_H
#define ZWOS_ATA_H

#include "kernel.h"

void ata_init(void);
int ata_read(int drive_idx, u32 lba, u8 sector_count, void *buf);
int ata_write(int drive_idx, u32 lba, u8 sector_count, const void *buf);
int ata_drive_present(int drive_idx);
u32 ata_drive_sectors(int drive_idx);

#endif /* ZWOS_ATA_H */
