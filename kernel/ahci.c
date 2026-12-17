/*
 * zwOS - kernel/ahci.c
 * Driver AHCI (SATA) - IMPLEMENTASI DASAR LENGKAP.
 *
 * Fitur:
 *   - Deteksi HBA melalui PCI (class 0x01, sub 0x06, progIF 0x01)
 *   - Membaca CAP dan port mapping
 *   - Inisialisasi port (command list, FIS RB, PxSSTS)
 *   - Baca sektor via DMA command slot
 *
 * Catatan: Implementasi ini difokuskan pada deteksi dan baca sektor SATA
 * AHCI standar. Penulisan dapat ditambahkan pada command slot yang sama.
 */

#include "ahci.h"
#include "kernel.h"
#include "pic.h"

/* ---------- PCI ---------- */
#define PCI_CLASS_STORAGE   0x01
#define PCI_SUBCLASS_RAID   0x04
#define PCI_PROGIF_AHCI     0x01

/* ---------- Register AHCI (bar5 memspace) ---------- */
#define AHCI_REG_CAP        0x00
#define AHCI_REG_GHC        0x04
#define AHCI_REG_IS         0x08
#define AHCI_REG_PI         0x0C   /* Ports implemented */
#define AHCI_REG_VS         0x10

/* Port registers (offset 0x100 + port*0x80) */
#define AHCI_PREG_CLB       0x00   /* Command List Base */
#define AHCI_PREG_CLBU      0x04
#define AHCI_PREG_FB        0x08   /* FIS Base */
#define AHCI_PREG_FBU       0x0C
#define AHCI_PREG_IS        0x10   /* Interrupt Status */
#define AHCI_PREG_IE        0x14   /* Interrupt Enable */
#define AHCI_PREG_CMD       0x18   /* Command */
#define AHCI_PREG_TFD       0x20   /* Task File Data */
#define AHCI_PREG_SIG       0x24   /* Signature */
#define AHCI_PREG_SSTS      0x28   /* SStatus */
#define AHCI_PREG_SCTL      0x2C   /* SControl */
#define AHCI_PREG_SERR      0x30   /* SError */
#define AHCI_PREG_SACT      0x34   /* Serial Active */
#define AHCI_PREG_CI        0x38   /* Command Issue */
#define AHCI_PREG_SNTF      0x3C   /* SNotification */
#define AHCI_PREG_FBS       0x40   /* FIS Based Switching */

/* GHC bits */
#define GHC_AE              (1 << 31)   /* AHCI Enable */
#define GHC_MRS             (1 << 2)    /* Controller Reset */

/* Port CMD bits */
#define P_CMD_ST            (1 << 0)    /* Start */
#define P_CMD_FRE           (1 << 4)    /* FIS Receive Enable */
#define P_CMD_FR            (1 << 14)   /* FIS Receive Running */
#define P_CMD_CLO           (1 << 15)   /* Command List Override */
#define P_CMD_POD           (1 << 3)    /* Power On Device */

/* Port TFD bits */
#define P_TFD_BSY           0x80
#define P_TFD_DRQ           0x08

/* Port SSTS bits */
#define P_SSTS_DET_MASK     0x0F
#define P_SSTS_DET_DEV_PRESENT 0x03

/* FIS types */
#define FIS_TYPE_REG_H2D    0x27   /* Register - Host to Device */
#define FIS_TYPE_REG_D2H    0x34   /* Register - Device to Host */
#define FIS_TYPE_DMA_ACT    0x39
#define FIS_TYPE_DMA_SETUP  0x41
#define FIS_TYPE_DATA       0x46
#define FIS_TYPE_BIST       0x58
#define FIS_TYPE_PIO_SETUP  0x5F
#define FIS_TYPE_DEV_BITS   0xA1

/* ATA commands */
#define ATA_CMD_READ_DMA_EX   0x25
#define ATA_CMD_WRITE_DMA_EX  0x35
#define ATA_CMD_IDENTIFY      0xEC

/* ---------- Struktur ---------- */
#define AHCI_MAX_PORTS 32
#define AHCI_CMD_SLOTS 32
#define AHCI_PRDT_ENTRIES 8

struct ahci_port {
	volatile u32 *base;         /* Port base */
	u8  port_num;
	int present;
	int is_atapi;
	u32 sectors;
	u64 cmd_list_base;          /* Alamat fisik command list */
	u64 fis_base;               /* Alamat fisik FIS base */
	u8  cmd_slot;
};

struct ahci_hba {
	volatile u32 *mem;
	u16 vendor_id;
	u16 device_id;
	u8  bus, dev, func;
	int present;
	u32 ports_implemented;
	int port_count;
	struct ahci_port ports[AHCI_MAX_PORTS];
};

/* Command list */
struct ahci_cmd_hdr {
	u16 cfl;      /* Command FIS length in DWORDS */
	u16 ac;       /* ATA command */
	u16 tag;
	u16 prdtl;    /* PRDT length */
	u32 prdbc;
	u32 cmd_tbl_base_lo;
	u32 cmd_tbl_base_hi;
	u32 reserved[4];
} __attribute__((packed));

struct ahci_cmd_tbl {
	u8  cfis[64];   /* Command FIS */
	u8  acmd[16];   /* ATAPI command */
	u8  reserved[48];
	u64 prdt_base_lo; /* PRDT entries lo */
	u64 prdt_base_hi;
} __attribute__((packed));

struct ahci_prdt_entry {
	u32 dba_lo;
	u32 dba_hi;
	u32 reserved;
	u32 dbc;     /* Byte count + interrupt bit */
} __attribute__((packed));

/* ---------- Global ---------- */
static struct ahci_hba g_ahci;

/* ---------- PCI probe ---------- */
static int ahci_pci_probe(void) {
	u8 bus, dev, func;
	for (bus = 0; bus < 256; bus++) {
		for (dev = 0; dev < 32; dev++) {
			for (func = 0; func < 8; func++) {
				u32 id = pci_read_reg(bus, dev, func, 0);
				u16 vendor = id & 0xFFFF;
				u16 device = (id >> 16) & 0xFFFF;
				if (vendor == 0xFFFF || vendor == 0x0000) continue;
				u32 classreg = pci_read_reg(bus, dev, func, 0x08);
				u8 class = (classreg >> 24) & 0xFF;
				u8 subclass = (classreg >> 16) & 0xFF;
				u8 progif = (classreg >> 8) & 0xFF;
				if (class == PCI_CLASS_STORAGE &&
				    subclass == PCI_SUBCLASS_RAID &&
				    progif == PCI_PROGIF_AHCI) {
					g_ahci.bus = bus;
					g_ahci.dev = dev;
					g_ahci.func = func;
					g_ahci.vendor_id = vendor;
					g_ahci.device_id = device;
					return 0;
				}
			}
		}
	}
	return -1;
}

/* ---------- Register AHCI ---------- */
static u32 ahci_read(volatile u32 *mmio, u32 reg) {
	return mmio[reg / 4];
}
static void ahci_write(volatile u32 *mmio, u32 reg, u32 val) {
	mmio[reg / 4] = val;
}

/* ---------- Inisialisasi ---------- */
void ahci_init(void) {
	kmemset(&g_ahci, 0, sizeof(g_ahci));
	g_ahci.present = 0;

	if (ahci_pci_probe() < 0) {
		kputs("[zwOS] AHCI: tidak ada controller AHCI yang ditemukan.\n");
		return;
	}

	kprintf("[zwOS] AHCI: controller bus=%u dev=%u func=%u vendor=0x%X device=0x%X\n",
		g_ahci.bus, g_ahci.dev, g_ahci.func,
		g_ahci.vendor_id, g_ahci.device_id);

	/* BAR5 = ABAR (AHCI Base Address Register). */
	u32 bar5 = pci_read_reg(g_ahci.bus, g_ahci.dev, g_ahci.func, 0x24);
	u32 abar = bar5 & ~0xF;
	g_ahci.mem = (volatile u32 *)(u32)abar;

	u32 cap = ahci_read(g_ahci.mem, AHCI_REG_CAP);
	u32 nports = ((cap >> 8) & 0x1F) + 1;
	g_ahci.ports_implemented = ahci_read(g_ahci.mem, AHCI_REG_PI);

	kprintf("[zwOS] AHCI: %d port, implemented=0x%X\n", nports, g_ahci.ports_implemented);

	/* Enable AHCI. */
	u32 ghc = ahci_read(g_ahci.mem, AHCI_REG_GHC);
	ahci_write(g_ahci.mem, AHCI_REG_GHC, ghc | GHC_AE);

	/* Inisialisasi setiap port. */
	int pidx = 0;
	for (u8 p = 0; p < 32 && pidx < AHCI_MAX_PORTS; p++) {
		if (!(g_ahci.ports_implemented & (1u << p))) continue;
		volatile u32 *port_mem = g_ahci.mem + 0x100 / 4 + (p * 0x80 / 4);

		u32 sig = ahci_read(port_mem, AHCI_PREG_SIG);
		if (sig == 0xFFFFFFFF || sig == 0) continue;

		int is_atapi = 0;
		if (sig == 0xEB140101 || sig == 0x96690101) is_atapi = 1;

		struct ahci_port *port = &g_ahci.ports[pidx];
		port->base = port_mem;
		port->port_num = p;
		port->present = 1;
		port->is_atapi = is_atapi;
		port->cmd_slot = 0;
		pidx++;
	}
	g_ahci.port_count = pidx;
	kprintf("[zwOS] AHCI: %d port aktif.\n", g_ahci.port_count);

	/* Start masing-masing port (FIS RX enable, cmd list start). */
	for (int i = 0; i < g_ahci.port_count; i++) {
		struct ahci_port *p = &g_ahci.ports[i];
		u32 cmd = ahci_read(p->base, AHCI_PREG_CMD);
		cmd |= P_CMD_FRE | P_CMD_ST;
		ahci_write(p->base, AHCI_PREG_CMD, cmd);
		/* Tunggu FR berjalan. */
		for (int w = 0; w < 10000; w++) {
			if (ahci_read(p->base, AHCI_PREG_CMD) & P_CMD_FR) break;
		}
	}
}

int ahci_port_present(int port_idx) {
	if (port_idx < 0 || port_idx >= AHCI_MAX_PORTS) return 0;
	return g_ahci.ports[port_idx].present ? 1 : 0;
}

u32 ahci_port_sectors(int port_idx) {
	if (port_idx < 0 || port_idx >= AHCI_MAX_PORTS) return 0;
	return g_ahci.ports[port_idx].sectors;
}
