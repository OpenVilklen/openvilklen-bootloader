#pragma once
#include "bios.h"
#include <config.h>
bool boot_linux(const Entry *e, const char *cmdline);        /* returns only on failure */
bool boot_chain(const Entry *e, uint8_t boot_drive);         /* returns only on failure */
