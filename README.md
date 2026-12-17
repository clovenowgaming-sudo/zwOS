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
| File manager bawaan | Stub (daftar demo) |
| Browser bawaan (zwBrowser) | Stub window + halaman placeholder |
| Driver e1000 | Stub (antarmuka siap) |
| Driver ATA / AHCI | Stub (antarmuka siap) |
| TCP/IP stack | Stub (native atau lwIP) |
| TLS (mbedTLS) untuk HTTPS | Belum — hook siap di `kernel/net/` |
| Mesin JavaScript (var, function, loop, DOM) | Belum — hook siap |
| Rendering TTF halus (FreeType / stb_truetype) | Belum — hook di `kernel/gui/font.c`, saat ini font bitmap built-in |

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

## Roadmap (yang belum diimplementasi)

1. **TCP/IP stack** — tulis native di `kernel/net/` atau integrasikan **lwIP**; pasang ke driver `e1000`.
2. **TLS / HTTPS** — integrasikan **mbedTLS** (ringan, untuk embedded) di `kernel/net/` untuk koneksi browser aman.
3. **Mesin JavaScript** — implementasi minimal yang mendukung variabel, function, loop, dan manipulasi DOM dasar (`getElementById`, `innerHTML`).
4. **Renderer HTML dasar** — parser HTML sederhana + box model.
5. **Font vektor/TTF** — pasang **FreeType** atau **stb_truetype** di `kernel/gui/font.c` (`font_render_ttf`) sehingga teks halus, tidak pixelated. Ganti `font_mode` ke `FONT_TTF`.

---

## Lisensi

Sebelum publikasi, tambahkan berkas LICENSE (disarankan MIT atau BSD-2-Clause untuk proyek OS hobi).
