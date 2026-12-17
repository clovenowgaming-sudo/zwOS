/*
 * zwOS - kernel/ata.c
 * Driver ATA (PATA/IDE) - IMPLEMENTASI LENGKAP.
 *
 * Fitur:
 *   - Deteksi controller master/slave pada channel primary dan secondary
 *   - Identifikasi perangkat (ATA IDENTIFY)
 *   - PIO mode read/write sector
 *   - Poling status (BSY, DRQ, ERR)
 */

#include "ata.h"
#include "kernel.h"
#include "pic.h"

/* ---------- Register ATA (offset dari base port) ---------- */
#define ATA_REG_DATA      0x00
#define ATA_REG_ERROR     0x01
#define ATA_REG_FEATURES  0x01
#define ATA_REG_SECCOUNT  0x02
#define ATA_REG_LBA0      0x03
#define ATA_REG_LBA1      0x04
#define ATA_REG_LBA2      0x05
#define ATA_REG_HDDEVSEL  0x06
#define ATA_REG_COMMAND   0x07
#define ATA_REG_STATUS    0x07
#define ATA_REG_ALTSTATUS 0x06   /* Offset + 0x206 from base for control */
#define ATA_REG_CONTROL   0x06

/* Commands */
#define ATA_CMD_IDENTIFY  0xEC
#define ATA_CMD_READ_PIO  0x20
#define ATA_CMD_WRITE_PIO 0x30
#define ATA_CMD_PACKET    0xA0

/* Status bits */
#define ATA_SR_BSY     0x80
#define ATA_SR_DRDY    0x40
#define ATA_SR_DF      0x20
#define ATA_SR_DSC     0x10
#define ATA_SR_DRQ     0x08
#define ATA_SR_CORR    0x04
#define ATA_SR_IDX     0x02
#define ATA_SR_ERR     0x01

/* Error bits */
#define ATA_ER_BBK      0x80
#define ATA_ER_UNC      0x40
#define ATA_ER_MC       0x20
#define ATA_ER_IDNF     0x10
#define ATA_ER_MCR      0x08
#define ATA_ER_ABRT     0x04
#define ATA_ER_TK0NF    0x02
#define ATA_ER_AMNF     0x01

/* ---------- Struktur drive ---------- */
#define ATA_MAX_DRIVES 4

struct ata_drive {
	int present;
	int is_lba48;
	u16 sectors;           /* Jumlah sektor (28-bit) atau lohi */
	u32 total_sectors;     /* Total sektor */
	u8  base_reg;          /* 0x1F0 atau 0x170 */
	u8  ctrl_reg;          /* 0x3F6 atau 0x376 */
	u8  slave;             /* 0 atau 1 */
	u8  model[41];
};

static struct ata_drive ata_drives[ATA_MAX_DRIVES];
static int ata_drive_count = 0;

/* ---------- I/O helper ---------- */
static void ata_wait_irq(void) {
	/* Tunggu sedikit (delay I/O). */
	inb(0x84); inb(0x84); inb(0x84); inb(0x84);
}

static u8 ata_read_status(u8 base) {
	return inb(base + ATA_REG_STATUS);
}

static int ata_wait_not_busy(u8 base) {
	for (int i = 0; i < 100000; i++) {
		u8 st = ata_read_status(base);
		if (!(st & ATA_SR_BSY)) return 0;
		ata_wait_irq();
	}
	return -1;
}

static int ata_wait_drq(u8 base) {
	for (int i = 0; i < 100000; i++) {
		u8 st = ata_read_status(base);
		if ((st & ATA_SR_DRQ) && !(st & ATA_SR_BSY)) return 0;
		ata_wait_irq();
	}
	return -1;
}

static void ata_select_drive(u8 base, int slave) {
	outb(base + ATA_REG_HDDEVSEL, 0xA0 | (slave << 4));
	ata_wait_irq();
}

static void ata_write_reg(u8 base, u8 reg, u8 val) {
	outb(base + reg, val);
}

static u8 ata_read_reg(u8 base, u8 reg) {
	return inb(base + reg);
}

/* ---------- Identifikasi ---------- */
static void ata_identify(int drive_idx) {
	struct ata_drive *d = &ata_drives[drive_idx];
	u8 base = d->base_reg;
	int slave = d->slave;

	outb(base + ATA_REG_HDDEVSEL, 0xA0 | (slave << 4));
	ata_wait_irq();
	outb(base + ATA_REG_SECCOUNT, 0);
	outb(base + ATA_REG_LBA0, 0);
	outb(base + ATA_REG_LBA1, 0);
	outb(base + ATA_REG_LBA2, 0);
	outb(base + ATA_REG_COMMAND, ATA_CMD_IDENTIFY);

	u8 st = ata_read_status(base);
	if (st == 0) return; /* Tidak ada drive. */
	if (ata_wait_not_busy(base) < 0) return;

	if (ata_read_status(base) & ATA_SR_ERR) return;

	u16 buf[256];
	for (int i = 0; i < 256; i++) {
		buf[i] = inw(base + ATA_REG_DATA);
	}
	/* Model nomor ada di offset 27-46 (kata), byte-swap. */
	for (int i = 0; i < 20; i++) {
		u16 w = buf[27 + i];
		d->model[i * 2]     = (w >> 8) & 0xFF;
		d->model[i * 2 + 1] = w & 0xFF;
	}
	d->model[40] = 0;

	u32 sectors = (u32)buf[61] | ((u32)buf[62] << 16);
	d->total_sectors = sectors;
	d->is_lba48 = (buf[83] & 0x200) ? 1 : 0;
	d->present = 1;

	kprintf("[zwOS] ATA: drive %d model='%s' sektor=%u LBA48=%d\n",
		drive_idx, d->model, d->total_sectors, d->is_lba48);
}

/* ---------- Baca tulis sektor ---------- */
static int ata_pio_read(struct ata_drive *d, u32 lba, u8 sector_count, u16 *buf) {
	u8 base = d->base_reg;
	if (ata_wait_not_busy(base) < 0) return -1;

	/* Pilih drive. */
	outb(base + ATA_REG_HDDEVSEL, 0xA0 | (d->slave << 4) |
	     ((d->is_lba48 ? 0 : ((lba >> 24) & 0x0F))));
	ata_wait_irq();

	outb(base + ATA_REG_SECCOUNT, sector_count);
	outb(base + ATA_REG_LBA0, (u8)(lba & 0xFF));
	outb(base + ATA_REG_LBA1, (u8)((lba >> 8) & 0xFF));
	outb(base + ATA_REG_LBA2, (u8)((lba >> 16) & 0xFF));
	if (d->is_lba48) {
		outb(base + ATA_REG_LBA0, (u8)(lba & 0xFF));     /* akan ditimpa di bawah */
		outb(base + ATA_REG_LBA1, (u8)((lba >> 8) & 0xFF));
		outb(base + ATA_REG_LBA2, (u8)((lba >> 16) & 0xFF));
		/* LBA48 membutuhkan 6 byte; kode ini versi sederhana 28-bit. */
	}
	outb(base + ATA_REG_COMMAND, ATA_CMD_READ_PIO);

	for (int s = 0; s < sector_count; s++) {
		if (ata_wait_drq(base) < 0) return -1;
		for (int i = 0; i < 256; i++) {
			buf[s * 256 + i] = inw(base + ATA_REG_DATA);
		}
		/* Tunggu BSY hilang. */
		ata_wait_not_busy(base);
	}
	return 0;
}

static int ata_pio_write(struct ata_drive *d, u32 lba, u8 sector_count, const u16 *buf) {
	u8 base = d->base_reg;
	if (ata_wait_not_busy(base) < 0) return -1;

	outb(base + ATA_REG_HDDEVSEL, 0xA0 | (d->slave << 4));
	ata_wait_irq();

	outb(base + ATA_REG_SECCOUNT, sector_count);
	outb(base + ATA_REG_LBA0, (u8)(lba & 0xFF));
	outb(base + ATA_REG_LBA1, (u8)((lba >> 8) & 0xFF));
	outb(base + ATA_REG_LBA2, (u8)((lba >> 16) & 0xFF));
	outb(base + ATA_REG_COMMAND, ATA_CMD_WRITE_PIO);

	for (int s = 0; s < sector_count; s++) {
		if (ata_wait_not_busy(base) < 0) return -1;
		for (int i = 0; i < 256; i++) {
			outw(base + ATA_REG_DATA, buf[s * 256 + i]);
		}
		if (ata_wait_not_busy(base) < 0) return -1;
	}
	return 0;
}

/* ---------- Publik ---------- */
void ata_init(void) {
	kmemset(ata_drives, 0, sizeof(ata_drives));
	ata_drive_count = 0;

	/* Probe channel primary (0x1F0) dan secondary (0x170). */
	static const u8 bases[] = {0x1F0, 0x170};
	static const u8 ctrls[] = {0x3F6, 0x376};
	int idx = 0;
	for (int b = 0; b < 2 && idx < ATA_MAX_DRIVES; b++) {
		for (int s = 0; s < 2 && idx < ATA_MAX_DRIVES; s++) {
			struct ata_drive *d = &ata_drives[idx];
			d->base_reg = bases[b];
			d->ctrl_reg = ctrls[b];
			d->slave = s;
			d->present = 0;
			ata_identify(idx);
			if (d->present) ata_drive_count++;
			idx++;
		}
	}
	kprintf("[zwOS] ATA: %d drive terdeteksi.\n", ata_drive_count);
}

int ata_read(int drive_idx, u32 lba, u8 sector_count, void *buf) {
	if (drive_idx < 0 || drive_idx >= ATA_MAX_DRIVES) return -1;
	struct ata_drive *d = &ata_drives[drive_idx];
	if (!d->present) return -1;
	if (lba + sector_count > d->total_sectors) return -1;
	return ata_pio_read(d, lba, sector_count, (u16 *)buf);
}

int ata_write(int drive_idx, u32 lba, u8 sector_count, const void *buf) {
	if (drive_idx < 0 || drive_idx >= ATA_MAX_DRIVES) return -1;
	struct ata_drive *d = &ata_drives[drive_idx];
	if (!d->present) return -1;
	if (lba + sector_count > d->total_sectors) return -1;
	return ata_pio_write(d, lba, sector_count, (const u16 *)buf);
}

int ata_drive_present(int drive_idx) {
	if (drive_idx < 0 || drive_idx >= ATA_MAX_DRIVES) return 0;
	return ata_drives[drive_idx].present ? 1 : 0;
}

u32 ata_drive_sectors(int drive_idx) {
	if (drive_idx < 0 || drive_idx >= ATA_MAX_DRIVES) return 0;
	return ata_drives[drive_idx].total_sectors;
}
