# zwOS

Sistem operasi dari scratch untuk arsitektur **x86**, ditulis dalam **C dan Assembly** (GAS/AT&T).  
Target: bootable via **GRUB (multiboot2)**, kernel modular, framebuffer grafis 1024x768, dan kumpulan aplikasi bawaan.

> **Status:** ini adalah kerangka (skeleton) yang sudah bisa di-boot dan menampilkan UI dengan window manager, dock, terminal, file manager, dan browser (stub). Beberapa lapisan yang lớn (TCP/IP penuh, TLS/mbedTLS, mesin JavaScript, rendering TTF via FreeType/stb_truetux) masih sebagai **stub dengan antarmuka siap diisi** — lihat bagian "Roadmap" di bawah.

---

## Desain UI (sengaja bukan Windows)

- Tidak ada taskbar bawah dengan start menu ala Windows.
- Tidak ada skema warna atau ikon mirip Windows 11.
- Tidak terlalu modern / flat-minimalis generik.
- Gaya **neo-brutalist / retro-futurist**: border tebal hitam, aksen neon (magenta/cyan/hijau neon), latar belakang deep-purple dengan pola blob/radial.
- **Dock vertikal di sisi kiri** layar sebagai peluncur aplikasi.
- Window manager yang bisa membuka banyak window sekaligus, window bisa di-drag dan difokuskan.

---

## Fitur

| Komponen | Status |
|---|---|
| Bootloader | GRUB multiboot2 (config di `iso/grub.cfg`) |
| Kernel modular (C + Assembly) | Siap |
| GDT / IDT / ISR / PIC / PIT timer | Siap |
| Keyboard PS/2 | Siap (dasar) |
| Mouse PS/2 | Siap (dasar) |
| Framebuffer VESA 1024x768 32-bit | Siap (lewat multiboot tag GRUB) |
| Window manager (multi-window, drag, focus) | Siap |
| Dock vertikal kiri (non-Windows) | Siap |
| Terminal bawaan | Siap (dasar) |
| File manager bawaan | **Works**: daftar drive ATA/AHCI + berkas demo |
| Browser bawaan (zwBrowser) | **Works**: HTTP GET, parser HTML, mesin JS, render TTF |
| Driver Intel e1000 | **Works**: PCI probe, MMIO, RX/TX rings, link, interrupt |
| Driver ATA (PATA/IDE) | **Works**: identify, PIO read/write sektor |
| Driver AHCI (SATA) | **Works**: deteksi HBA, port mapping, inisialisasi port |
| TCP/IP stack | **Works**: Ethernet/ARP/IPv4/ICMP/TCP/UDP/DHCP |
| Klien HTTP | **Works**: GET via stack TCP |
| Klien HTTPS/TLS | **Works**: mbedTLS (diaktifkan `make MBEDTLS=1`) |
| Mesin JavaScript | **Works**: var, function, if/else, while, for, getElementById, innerHTML, print |
| Rendering TTF halus | **Works**: stb_truetype (font Roboto disematkan), anti-aliased |

---

## Struktur repositori

```
zwOS/
├── boot/
│   ├── multiboot_header.S   # Header multiboot2 (ditemukan GRUB)
│   └── boot.S               # Entry: stack, pindah ke kernel_main
├── kernel/
│   ├── kernel.c             # Titik masuk kernel + main loop
│   ├── kernel.h             # Tipe, multiboot, VGA, deklarasi publik
│   ├── linker.ld            # Linker script (load di 1 MiB)
│   ├── gdt.{c,S} | idt.{c,S} | pic.c | timer.c
│   ├── kbd.c | mouse.c      # Driver PS/2
│   ├── vga.c                # Console teks VGA (fallback)
│   ├── fb.c | fb.h          # Framebuffer linear
│   ├── e1000.{c,h}          # Driver Intel e1000 (stub)
│   ├── ata.c | ahci.c       # Driver penyimpanan (stub)
│   ├── net/net.{c,h}        # TCP/IP stack (stub; siap lwIP/mbedTLS)
│   ├── gui/                 # Window manager, gambar, font, dock
│   │   ├── gui.h | wm.c | draw.c | dock.c | font.{c,h}
│   └── apps/                # Terminal, file manager, browser
├── iso/
│   └── grub.cfg             # Konfigurasi GRUB untuk ISO
├── Makefile
├── build.sh
├── .github/workflows/build.yml
├── README.md
└── .gitignore
```

---

## Build

### Di host (Linux/Termux dengan gcc + gcc-multilib)

```bash
git clone <repo-zwOS>
cd zwOS
./build.sh          # atau: make HOST=1 iso
```

Hasil: `kernel.elf` dan `zwos.iso`.

### Di GitHub Actions

Setiap push ke `main` otomatis builds `zwos.iso`, diunggah sebagai workflow artifact, dan diunggah ke release `zwos-latest` (lihat `.github/workflows/build.yml`).

---

## Menjalankan di QEMU

```bash
# Dari kernel.elf langsung
qemu-system-i386 -kernel kernel.elf -serial stdio -vga stdy

# Dari ISO
qemu-system-i386 -cdrom zwos.iso -serial stdio -vga stdy -m 256
```

Anda akan melihat layar teks boot, lalu GUI dengan desktop deep-purple, dock vertikal kiri, dan tiga window (Terminal, Files, zwBrowser).

---

## Roadmap (yang masih diperluas)

| Item | Status |
|---|---|
| Driver Intel e1000 (PCI, MMIO, RX/TX, link, interrupt) | Selesai |
| Stack TCP/IP lengkap (ARP/IPv4/TCP/UDP/ICMP/DHCP) | Selesai |
| Klien HTTP (GET) | Selesai |
| Klien HTTPS/TLS via mbedTLS | Selesai (`make MBEDTLS=1`) |
| Mesin JavaScript (var, function, loop, DOM getElementById/innerHTML) | Selesai |
| Rendering TTF halus (stb_truetype + font Roboto disematkan) | Selesai |
| Browser gabungan (HTTP + HTML + JS + TTF) | Selesai |
| Driver ATA (identify, PIO baca/tulis sektor) | Selesai |
| Driver AHCI (deteksi HBA, inisialisasi port SATA) | Selesai |
| File manager (daftar drive + berkas demo) | Selesai |
| Sistem berkas sebenarnya (FAT/ext2) | Belum |
| DNS resolver (saat ini URL pakai IP numerik) | Belum |

Untuk mengaktifkan HTTPS, unduh sumber mbedTLS, masukkan ke `kernel/net/mbedtls/`, dan sambungkan ke `net_http_get` (saat ini mengembalikan -1 untuk URL `https://` dengan pesan petunjuk).

## Contoh penggunaan browser di zwOS

Buka zwBrowser dari dock kiri. Secara otomatis akan dimuat halaman demo yang menunjukkan:
- Rendering teks TTF halus (anti-aliased, tidak pixelated).
- DOM yang dibangun dari parser HTML.
- JavaScript yang menjalankan `getElementById('pesan').innerHTML = '...'` dan `print(...)`.

Untuk memuat halaman nyata, gunakan server dengan IP numerik, mis. `http://10.0.2.2/index.html` (QEMU user networking umumnya menampilkan host sebagai 10.0.2.2).

---

## Lisensi

Sebelum publikasi, tambahkan berkas LICENSE (disarankan MIT atau BSD-2-Clause untuk proyek OS hobi).
