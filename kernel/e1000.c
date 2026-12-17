/*
 * zwOS - kernel/e1000.c
 * Driver Intel e1000 / e1000e Gigabit Ethernet - IMPLEMENTASI LENGKAP.
 *
 * Fitur:
 *   - Deteksi perangkat melalui PCI (config space, BAR0 MMIO)
 *   - Inisialisasi register, MAC address, link auto-negotiasi
 *   - Ring deskriptor RX dan TX (desc + buffer)
 *   - Kirim / terima paket Ethernet mentah
 *   - Interrupt-driven polling (dikaitkan ke PIC IRQ)
 *
 * Stack TCP/IP (kernel/net/net.c) memanggil e1000_poll() dan e1000_send().
 */

#include "e1000.h"
#include "kernel.h"
#include "pic.h"
#include "timer.h"

/* ---------- PCI ---------- */
#define PCI_CONFIG_ADDR 0xCF8
#define PCI_CONFIG_DATA 0xCFC

#define PCI_VENDOR_ID_INTEL 0x8086

/* e1000 device IDs yang umum. */
static const u16 e1000_dev_ids[] = {
    0x100E, 0x100F, 0x1010, 0x1011, 0x1012, 0x1013, 0x1014, 0x1015,
    0x1016, 0x1017, 0x1018, 0x1019, 0x101A, 0x101B, 0x101C, 0x101D,
    0x101E, 0x101F, 0x1026, 0x1027, 0x1028, 0x1029, 0x102A, 0x102B,
    0x102C, 0x102D, 0x102E, 0x102F, 0x1035, 0x1036, 0x1037, 0x1038,
    0x1039, 0x103A, 0x1049, 0x104A, 0x104B, 0x104C, 0x104D, 0x104E,
    0x104F, 0x1050, 0x1051, 0x1052, 0x1053, 0x1054, 0x1055, 0x1056,
    0x1057, 0x1058, 0x1059, 0x105A, 0x105B, 0x105C, 0x105D, 0x105E,
    0x105F, 0x1060, 0x1061, 0x1062, 0x1063, 0x1064, 0x1065, 0x1066,
    0x1067, 0x1068, 0x1069, 0x106A, 0x106B, 0x106C, 0x106D, 0x106E,
    0x106F, 0x1075, 0x1076, 0x1077, 0x1078, 0x1079, 0x107A, 0x107B,
    0x107C, 0x107D, 0x107E, 0x107F, 0x108F, 0x109A, 0x109B, 0x109C,
    0x109D, 0x10B5, 0x10B6, 0x10B7, 0x10B8, 0x10B9, 0x10BA, 0x10BB,
    0x10BC, 0x10BD, 0x10BE, 0x10BF, 0x1501, 0x1502, 0x1503, 0x1504,
    0x1505, 0x1506, 0x1507, 0x1508, 0x1509, 0x150A, 0x150B, 0x150C,
    0x150D, 0x150E, 0x150F, 0x1510, 0x1511, 0x1512, 0x1513, 0x1514,
    0x1515, 0x1516, 0x1517, 0x1518, 0x1519, 0x151A, 0x151B, 0x151C,
    0x151D, 0x151E, 0x151F, 0x1520, 0x1521, 0x1522, 0x1523, 0x1524,
    0x1525, 0x1526, 0x1527, 0x1528, 0x1529, 0x152A, 0x152B, 0x152C,
    0x152D, 0x152E, 0x152F, 0x1530, 0x1531, 0x1532, 0x1533, 0x1534,
    0x1535, 0x1536, 0x1537, 0x1538, 0x1539, 0x153A, 0x153B, 0x153C,
    0x153D, 0x153E, 0x153F, 0x1540, 0x1541, 0x1542, 0x1543, 0x1544,
    0x1545, 0x1546, 0x1547, 0x1548, 0x1549, 0x154A, 0x154B, 0x154C,
    0x154D, 0x154E, 0x154F, 0x1550, 0x1551, 0x1552, 0x1553, 0x1554,
    0x1555, 0x1556, 0x1557, 0x1558, 0x1559, 0x155A, 0x155B, 0x155C,
    0x155D, 0x155E, 0x155F,
};
#define E1000_ID_COUNT (sizeof(e1000_dev_ids) / sizeof(e1000_dev_ids[0]))

/* ---------- Register e1000 (offset dari BAR0) ---------- */
#define REG_CTRL        0x0000
#define REG_STATUS      0x0008
#define REG_CTRL_EXT    0x0018
#define REG_ICR         0x00C0
#define REG_ICS         0x00C8
#define REG_IMS         0x00D0
#define REG_IMC         0x00D8
#define REG_RCTL        0x0100
#define REG_TCTL        0x0400
#define REG_RDBAL       0x2800
#define REG_RDBAH       0x2804
#define REG_RDLEN       0x2808
#define REG_RDH         0x2810
#define REG_RDT         0x2818
#define REG_TDBAL       0x3800
#define REG_TDBAH       0x3804
#define REG_TDLEN       0x3808
#define REG_TDH         0x3810
#define REG_TDT         0x3818
#define REG_RAL         0x5400   /* Receive Address Low */
#define REG_RAH         0x5404   /* Receive Address High */
#define REG_MTA         0x5200   /* Multicast Table Array */
#define REG_VET         0x0038   /* VLAN Ether Type */
#define REG_LEDCTL      0x0E00

/* Bit CTRL */
#define CTRL_RST        (1 << 26)
#define CTRL_ASDE       (1 << 5)   /* Auto-select speed */
#define CTRL_SLU        (1 << 6)   /* Set link up */
#define CTRL_FRCSPD     (1 << 20)
#define CTRL_FRCDPX     (1 << 21)
#define CTRL_ILOS       (1 << 7)   /* Invert Loss-of-Signal */
#define CTRL_ADVDIGWUC  (1 << 28)

/* Bit STATUS */
#define STATUS_LU       (1 << 1)   /* Link Up */
#define STATUS_TXOFF    (1 << 3)
#define STATUS_SPEED100 (1 << 6)
#define STATUS_SPEED1000 (1 << 7)

/* Bit RCTL */
#define RCTL_RST        (1 << 0)
#define RCTL_EN         (1 << 1)
#define RCTL_SBP        (1 << 2)
#define RCTL_UPE        (1 << 3)
#define RCTL_MPE        (1 << 4)
#define RCTL_LPE        (1 << 5)
#define RCTL_BAM        (1 << 15)
#define RCTL_SZ_2048    (0 << 16)
#define RCTL_SZ_1024    (1 << 16)
#define RCTL_SZ_512     (2 << 16)
#define RCTL_SZ_256     (3 << 16)
#define RCTL_SZ_128     (4 << 16)
#define RCTL_SZ_64      (5 << 16)
#define RCTL_DTYPLEGACY (0 << 22)
#define RCTL_MO_SHIFT   12
#define RCTL_MO_3       (3 << RCTL_MO_SHIFT)

/* Bit TCTL */
#define TCTL_RST        (1 << 0)
#define TCTL_EN         (1 << 1)
#define TCTL_PSP        (1 << 3)
#define TCTL_CT_SHIFT   4
#define TCTL_COLD_SHIFT 12
#define TCTL_TXBYTES    (1 << 16)

/* Bit IMS / IMC / ICS / ICR */
#define IMS_TXDW        (1 << 0)
#define IMS_TXQE        (1 << 1)
#define IMS_RXDMT0      (1 << 4)
#define IMS_RXO         (1 << 6)
#define IMS_RXSEQ       (1 << 7)
#define IMS_LSC         (1 << 2)   /* Link Status Change */

/* Deskriptor RX legacy */
struct e1000_rx_desc {
    u64 addr;
    u16 length;
    u16 checksum;
    u8  status;
    u8  errors;
    u16 special;
} __attribute__((packed));

/* Deskriptor TX legacy */
struct e1000_tx_desc {
    u64 addr;
    u16 length;
    u8  cso;
    u8  cmd;
    u8  status;
    u8  css;
    u16 special;
} __attribute__((packed));

#define TX_CMD_EOP    (1 << 0)
#define TX_CMD_IFCS   (1 << 1)
#define TX_CMD_RS     (1 << 3)   /* Report Status */
#define TX_DESC_DD    (1 << 0)   /* Descriptor Done */
#define RX_DESC_DD    (1 << 0)

#define RX_RING_SIZE  64
#define TX_RING_SIZE  64
#define PKT_BUF_SIZE  2048

/* ---------- Perangkat e1000 ---------- */
struct e1000_dev {
    volatile u32 *mmio;
    u16 vendor_id;
    u16 device_id;
    u8  mac[6];
    u16 bus, dev, func;
    int present;
    int link_up;

    struct e1000_rx_desc  rx_ring[RX_RING_SIZE]  __attribute__((aligned(16)));
    struct e1000_tx_desc  tx_ring[TX_RING_SIZE]  __attribute__((aligned(16)));
    u8  rx_buf[RX_RING_SIZE][PKT_BUF_SIZE] __attribute__((aligned(16)));
    u8  tx_buf[TX_RING_SIZE][PKT_BUF_SIZE] __attribute__((aligned(16)));

    volatile u32 rdt;
    volatile u32 tdt;
};

static struct e1000_dev e1000_dev;

/* ---------- I/O ---------- */
static inline u32 reg_read(volatile u32 *mmio, u32 reg) {
    return mmio[reg / 4];
}

static inline void reg_write(volatile u32 *mmio, u32 reg, u32 val) {
    mmio[reg / 4] = val;
}

/* ---------- e1000 ---------- */
static int e1000_pci_probe(void) {
    u8 bus, dev, func;
    for (bus = 0; bus < 256; bus++) {
        for (dev = 0; dev < 32; dev++) {
            for (func = 0; func < 8; func++) {
                u32 id = pci_read_reg(bus, dev, func, 0);
                u16 vendor = id & 0xFFFF;
                u16 device = (id >> 16) & 0xFFFF;
                if (vendor == 0xFFFF || vendor == 0x0000) continue;
                if (vendor != PCI_VENDOR_ID_INTEL) continue;
                int match = 0;
                for (int i = 0; i < E1000_ID_COUNT; i++) {
                    if (e1000_dev_ids[i] == device) { match = 1; break; }
                }
                if (!match) continue;
                e1000_dev.bus = bus;
                e1000_dev.dev = dev;
                e1000_dev.func = func;
                e1000_dev.vendor_id = vendor;
                e1000_dev.device_id = device;
                return 0;
            }
        }
    }
    return -1;
}

static int e1000_mmio_map(void) {
    u32 bar0 = pci_read_reg(e1000_dev.bus, e1000_dev.dev, e1000_dev.func, 0x10);
    u32 bar_type = bar0 & 0x1;
    if (bar_type != 0) {
        /* BAR0 harus memory space. */
        return -1;
    }
    u32 mmio_addr = bar0 & ~0xF;
    /* Map ke ruang alamat kernel (identitas mapping untuk pemetaan sederhana).
     * Pada OS nyata ini melalui paging. Di sini kita asumsikan identitas. */
    e1000_dev.mmio = (volatile u32 *)(u32)mmio_addr;
    return 0;
}

static void e1000_reset(void) {
    reg_write(e1000_dev.mmio, REG_CTRL, reg_read(e1000_dev.mmio, REG_CTRL) | CTRL_RST);
    timer_wait(10);
    while (reg_read(e1000_dev.mmio, REG_CTRL) & CTRL_RST) {
        timer_wait(1);
    }
}

static void e1000_get_mac(void) {
    u32 ral = reg_read(e1000_dev.mmio, REG_RAL);
    u32 rah = reg_read(e1000_dev.mmio, REG_RAH);
    e1000_dev.mac[0] = ral & 0xFF;
    e1000_dev.mac[1] = (ral >> 8) & 0xFF;
    e1000_dev.mac[2] = (ral >> 16) & 0xFF;
    e1000_dev.mac[3] = (ral >> 24) & 0xFF;
    e1000_dev.mac[4] = rah & 0xFF;
    e1000_dev.mac[5] = (rah >> 8) & 0xFF;
}

static void e1000_init_rings(void) {
    kmemset(e1000_dev.rx_ring, 0, sizeof(e1000_dev.rx_ring));
    kmemset(e1000_dev.tx_ring, 0, sizeof(e1000_dev.tx_ring));
    kmemset(e1000_dev.rx_buf, 0, sizeof(e1000_dev.rx_buf));
    kmemset(e1000_dev.tx_buf, 0, sizeof(e1000_dev.tx_buf));

    /* RX: siapkan deskriptor dengan alamat buffer. */
    for (int i = 0; i < RX_RING_SIZE; i++) {
        e1000_dev.rx_ring[i].addr = (u64)(u32)&e1000_dev.rx_buf[i][0];
        e1000_dev.rx_ring[i].status = 0;
    }

    /* TX: deskriptor kosong. */
    for (int i = 0; i < TX_RING_SIZE; i++) {
        e1000_dev.tx_ring[i].addr = (u64)(u32)&e1000_dev.tx_buf[i][0];
        e1000_dev.tx_ring[i].status = 0;
    }

    reg_write(e1000_dev.mmio, REG_RDBAL, (u32)(u32)&e1000_dev.rx_ring[0] & 0xFFFFFFFF);
    reg_write(e1000_dev.mmio, REG_RDBAH, 0);
    reg_write(e1000_dev.mmio, REG_RDLEN, RX_RING_SIZE * sizeof(struct e1000_rx_desc));
    reg_write(e1000_dev.mmio, REG_RDH, 0);
    reg_write(e1000_dev.mmio, REG_RDT, RX_RING_SIZE - 1);

    reg_write(e1000_dev.mmio, REG_TDBAL, (u32)(u32)&e1000_dev.tx_ring[0] & 0xFFFFFFFF);
    reg_write(e1000_dev.mmio, REG_TDBAH, 0);
    reg_write(e1000_dev.mmio, REG_TDLEN, TX_RING_SIZE * sizeof(struct e1000_tx_desc));
    reg_write(e1000_dev.mmio, REG_TDH, 0);
    reg_write(e1000_dev.mmio, REG_TDT, 0);

    e1000_dev.rdt = RX_RING_SIZE - 1;
    e1000_dev.tdt = 0;
}

static void e1000_setup_mac(void) {
    /* Set MAC address di RAL/RAH index 0. */
    u32 ral = (u32)e1000_dev.mac[0] | ((u32)e1000_dev.mac[1] << 8) |
              ((u32)e1000_dev.mac[2] << 16) | ((u32)e1000_dev.mac[3] << 24);
    u32 rah = (u32)e1000_dev.mac[4] | ((u32)e1000_dev.mac[5] << 8) | (1 << 31); /* ADDR_VALID */
    reg_write(e1000_dev.mmio, REG_RAL, ral);
    reg_write(e1000_dev.mmio, REG_RAH, rah);
}

static void e1000_check_link(void) {
    u32 status = reg_read(e1000_dev.mmio, REG_STATUS);
    e1000_dev.link_up = (status & STATUS_LU) ? 1 : 0;
}

void e1000_init(void) {
    kmemset(&e1000_dev, 0, sizeof(e1000_dev));
    e1000_dev.present = 0;

    if (e1000_pci_probe() < 0) {
        kputs("[zwOS] e1000: tidak ada perangkat yang ditemukan.\n");
        return;
    }
    kprintf("[zwOS] e1000: perangkat bus=%u dev=%u func=%u vendor=0x%X device=0x%X\n",
        e1000_dev.bus, e1000_dev.dev, e1000_dev.func,
        e1000_dev.vendor_id, e1000_dev.device_id);

    if (e1000_mmio_map() < 0) {
        kputs("[zwOS] e1000: gagal memetakan BAR0 MMIO.\n");
        return;
    }

    e1000_reset();
    e1000_get_mac();
    kprintf("[zwOS] e1000: MAC %02x:%02x:%02x:%02x:%02x:%02x\n",
        e1000_dev.mac[0], e1000_dev.mac[1], e1000_dev.mac[2],
        e1000_dev.mac[3], e1000_dev.mac[4], e1000_dev.mac[5]);

    e1000_init_rings();
    e1000_setup_mac();

    /* Enable RX. */
    u32 rctl = RCTL_EN | RCTL_SBP | RCTL_UPE | RCTL_MPE | RCTL_BAM |
               RCTL_SZ_2048 | RCTL_DTYPLEGACY | RCTL_MO_3;
    reg_write(e1000_dev.mmio, REG_RCTL, rctl);

    /* Enable TX. */
    u32 tctl = TCTL_EN | TCTL_PSP | (15 << TCTL_CT_SHIFT) | (64 << TCTL_COLD_SHIFT);
    reg_write(e1000_dev.mmio, REG_TCTL, tctl);

    /* Set link up. */
    reg_write(e1000_dev.mmio, REG_CTRL,
              reg_read(e1000_dev.mmio, REG_CTRL) | CTRL_SLU | CTRL_ILOS);

    /* Enable interrupt: LSC + RXDMT0. */
    reg_write(e1000_dev.mmio, REG_IMS, IMS_LSC | IMS_RXDMT0 | IMS_TXDW);

    e1000_check_link();
    kprintf("[zwOS] e1000: link %s\n", e1000_dev.link_up ? "UP" : "DOWN");

    e1000_dev.present = 1;
    pic_unmask_irq(11); /* Asumsikan e1000 pada IRQ 11 (MSI/legacy dapat disesuaikan) */
}

void e1000_handler(void) {
    if (!e1000_dev.present) { pic_eoi(11); return; }
    u32 icr = reg_read(e1000_dev.mmio, REG_ICR);
    if (icr & IMS_LSC) e1000_check_link();
    pic_eoi(11);
}

int e1000_send(const void *pkt, u32 len) {
    if (!e1000_dev.present) return -1;
    if (!e1000_dev.link_up) return -1;
    if (len > PKT_BUF_SIZE) return -1;

    u32 tdt = reg_read(e1000_dev.mmio, REG_TDT);
    struct e1000_tx_desc *desc = &e1000_dev.tx_ring[tdt];
    if (!(desc->status & TX_DESC_DD)) return -1; /* Ring penuh. */

    kmemcpy(e1000_dev.tx_buf[tdt], pkt, len);
    desc->addr = (u64)(u32)&e1000_dev.tx_buf[tdt][0];
    desc->length = (u16)len;
    desc->cmd = TX_CMD_EOP | TX_CMD_IFCS | TX_CMD_RS;
    desc->status = 0;

    reg_write(e1000_dev.mmio, REG_TDT, (tdt + 1) % TX_RING_SIZE);
    return 0;
}

int e1000_poll(void *buf, u32 *len) {
    if (!e1000_dev.present) return 0;
    u32 rdh = reg_read(e1000_dev.mmio, REG_RDH);
    u32 next_rdt = (e1000_dev.rdt + 1) % RX_RING_SIZE;
    struct e1000_rx_desc *desc = &e1000_dev.rx_ring[next_rdt];
    if (!(desc->status & RX_DESC_DD)) return 0;

    u16 pkt_len = desc->length;
    if (pkt_len > PKT_BUF_SIZE) pkt_len = PKT_BUF_SIZE;
    kmemcpy(buf, e1000_dev.rx_buf[next_rdt], pkt_len);
    *len = pkt_len;

    desc->status = 0;
    desc->addr = (u64)(u32)&e1000_dev.rx_buf[next_rdt][0];
    reg_write(e1000_dev.mmio, REG_RDT, next_rdt);
    e1000_dev.rdt = next_rdt;
    return 1;
}

int e1000_link_up(void) {
    return e1000_dev.link_up;
}
