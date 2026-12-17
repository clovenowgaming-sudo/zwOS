#!/usr/bin/env bash
# zwOS - build.sh
# Convenience wrapper. Builds kernel.elf and (if available) a bootable ISO.
set -euo pipefail

echo "== zwOS build =="

if command -v i686-elf-gcc >/dev/null 2>&1; then
	echo "Using i686-elf cross toolchain."
	make "$@"
elif command -v gcc >/dev/null 2>&1; then
	echo "Using host gcc (-m32). Make sure gcc-multilib is installed."
	make HOST=1 "$@"
else
	echo "Error: no gcc found." >&2
	exit 1
fi

echo "== Done =="
