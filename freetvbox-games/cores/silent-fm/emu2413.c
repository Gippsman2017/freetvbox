#include <string.h>
#include "emu2413.h"

#define REGISTER_MASK 0x3f

static YM2413_OPLL chip;

void YM2413Init(void) {
  memset(&chip, 0, sizeof chip);
}

void YM2413ResetChip(void) {
  memset(&chip, 0, sizeof chip);
}

int YM2413Update(void) {
  return 0;
}

void YM2413Write(unsigned int a, unsigned int v) {
  if (!(a & 1)) {
    chip.address = (uint8_t)v;
    return;
  }
  chip.registers[chip.address & REGISTER_MASK] = (uint8_t)v;
}

unsigned int YM2413Read(void) {
  return 0xff;
}

unsigned char *YM2413GetContextPtr(void) {
  return (unsigned char *)&chip;
}

unsigned int YM2413GetContextSize(void) {
  return sizeof chip;
}

void YM2413ValidateContext(void) {
}
