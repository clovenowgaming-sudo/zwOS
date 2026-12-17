/*
 * zwOS - kernel/ahci.h
 * Header driver AHCI.
 */

#ifndef ZWOS_AHCI_H
#define ZWOS_AHCI_H

#include "kernel.h"

void ahci_init(void);
int ahci_port_present(int port_idx);
u32 ahci_port_sectors(int port_idx);

#endif /* ZWOS_AHCI_H */
