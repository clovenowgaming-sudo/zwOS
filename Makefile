# zwOS - Makefile
#
# Toolchain:
#   Preferred: i686-elf cross compiler (e.g. from https://github.com/...)
#   Fallback: host gcc with -m32 (needs gcc-multilib on Linux).
#
#   To use host gcc:   make CROSS= HOST=1
#   To use cross:      make (default CROSS=i686-elf-)

# ---------------------------------------------------------------- toolchain
CROSS ?= i686-elf-
HOST ?= 0

ifeq ($(HOST),1)
	CC = gcc
	AS = gcc
	ARCH_FLAGS = -m32
else
	CC = $(CROSS)gcc
	AS = $(CROSS)gcc
	ARCH_FLAGS =
endif

CFLAGS  = -ffreestanding -fno-builtin -fno-exceptions -fno-leading-underscore \
          -fno-stack-protector -Wall -Wextra -O2 -U_FORTIFY_SOURCE $(ARCH_FLAGS) \
          -I. -Ikernel -Ikernel/lib -Ikernel/gui -Ikernel/apps -Ikernel/net \
          -Ikernel/net/mbedtls/mbedtls-3.6.0/include
ASFLAGS = -ffreestanding -nostdinc $(ARCH_FLAGS) \
          -I. -Ikernel -Ikernel/lib -Ikernel/gui -Ikernel/apps -Ikernel/net \
          -Ikernel/net/mbedtls/mbedtls-3.6.0/include
LDFLAGS = -T kernel/linker.ld -nostdlib $(ARCH_FLAGS) -lgcc

# ---------------------------------------------------------------- paths
KERNEL_ELF = kernel.elf
ISO_DIR    = isodir
ISO        = zwos.iso

# Aktifkan mbedTLS untuk HTTPS: make MBEDTLS=1
MBEDTLS ?= 0

C_SRCS = $(shell find kernel -name '*.c' -not -path 'kernel/net/*lwip*' \
                          -not -path 'kernel/net/mbedtls/*')
ASM_SRCS = boot/multiboot_header.S boot/boot.S kernel/gdt_asm.S kernel/idt_asm.S

C_OBJS = $(C_SRCS:.c=.o)
ASM_OBJS = $(ASM_SRCS:.S=.o)
FONT_OBJ = kernel/gui/fonts/font.o   # TTF disematkan sebagai object file via objcopy

ifeq ($(MBEDTLS),1)
	CFLAGS += -DZWOS_USE_MBEDTLS
	MBEDTLS_LIB = kernel/net/mbedtls/mbedtls-3.6.0/library
	# Hanya ambil file yang diperlukan untuk TLS client agar build cepat.
	MBEDTLS_NEEDED = ssl_tls.c ssl_tls13_client.c ssl_tls13_generic.c ssl_tls13_keys.c ssl_tls13_server.c entropy.c ctr_drbg.c cipher.c cmac.c \
	                 gcm.c ccm.c chacha20.c chachapoly.c poly1305.c sha256.c sha512.c md5.c md.c \
	                 pk.c ecdsa.c ecdh.c bignum.c oid.c platform.c error.c debug.c \
	                 constant_time.c timing.c version.c
	MBEDTLS_OBJS = $(addprefix $(MBEDTLS_LIB)/,$(MBEDTLS_NEEDED:.c=.o))
endif

OBJS = $(ASM_OBJS) $(C_OBJS) $(FONT_OBJ)

# ---------------------------------------------------------------- targets
.PHONY: all clean iso run distclean

all: $(KERNEL_ELF)

kernel.elf: $(OBJS) kernel/linker.ld
	@echo "  LD  $@"
	# Kompilasi sumber mbedTLS secara inline (saat MBEDTLS=1)
	@if [ "$(MBEDTLS)" = "1" ]; then \
		for f in $(MBEDTLS_NEEDED); do \
			$(CC) $(CFLAGS) -c $(MBEDTLS_LIB)/$$f -o $(MBEDTLS_LIB)/$${f%.c}.o; \
		done; \
	fi
	$(CC) -o $@ $(OBJS) $(MBEDTLS_OBJS) $(LDFLAGS)
	@echo "  OK  kernel.elf ready (multiboot2, x86, ~1M load addr)"

%.o: %.c
	@echo "  CC  $<"
	$(CC) $(CFLAGS) -c $< -o $@

%.o: %.S
	@echo "  AS  $<"
	$(AS) $(ASFLAGS) -c $< -o $@

# Sematkan font TTF sebagai object file (symbol: _binary_*_start/_end/_size).
kernel/gui/fonts/font.o: kernel/gui/fonts/font.ttf
	@echo "  OBJCOPY $<"
	@objcopy -I binary -O elf32-i386 $< $@ || (echo "  WARN objcopy tidak tersedia, font TTF tidak disematkan" && touch $@)

# Kompilasi sumber mbedTLS (path lengkap agar make menemukan rule).
kernel/net/mbedtls/mbedtls-3.6.0/library/%.o: kernel/net/mbedtls/mbedtls-3.6.0/library/%.c
	@echo "  CC  $<"
	$(CC) $(CFLAGS) -c $< -o $@

# Build a bootable GRUB ISO (requires grub-mkrescue / xorriso).
iso: $(KERNEL_ELF)
	@rm -rf $(ISO_DIR)
	@mkdir -p $(ISO_DIR)/boot/grub
	@cp $(KERNEL_ELF) $(ISO_DIR)/boot/kernel.elf
	@cp iso/grub.cfg $(ISO_DIR)/boot/grub/grub.cfg
	@if command -v grub-mkrescue >/dev/null 2>&1; then \
		grub-mkrescue -o $(ISO) $(ISO_DIR) && echo "  OK  $(ISO)"; \
	else \
		echo "  WARN grub-mkrescue not found; ISO not built."; \
		echo "  Install grub-pc-bin/xorriso or run on GitHub Actions."; \
	fi

run: $(KERNEL_ELF)
	@if command -v qemu-system-i386 >/dev/null 2>&1; then \
		qemu-system-i386 -kernel $(KERNEL_ELF) -serial stdio -vga stdy; \
	elif command -v qemu-system-x86_64 >/dev/null 2>&1; then \
		qemu-system-x86_64 -kernel $(KERNEL_ELF) -serial stdio -vga stdy; \
	else \
		echo "  WARN qemu not found. Install qemu and run:"; \
		echo "    qemu-system-i386 -kernel kernel.elf -serial stdio -vga stdy"; \
	fi

run-iso: $(ISO)
	@if command -v qemu-system-i386 >/dev/null 2>&1; then \
		qemu-system-i386 -cdrom $(ISO) -serial stdio -vga stdy -m 256; \
	else \
		echo "  WARN qemu not found."; \
	fi

clean:
	rm -f $(OBJS) $(KERNEL_ELF)
	rm -rf $(ISO_DIR) $(ISO)

distclean: clean
