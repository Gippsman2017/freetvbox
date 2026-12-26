#ifndef FREETVBOX_SILENT_FM_H
#define FREETVBOX_SILENT_FM_H

#include <stdint.h>

typedef struct {
  uint8_t address;
  uint8_t registers[64];
} YM2413_OPLL;

#ifdef __cplusplus
extern "C" {
#endif

void YM2413Init(void);
void YM2413ResetChip(void);
int YM2413Update(void);
void YM2413Write(unsigned int a, unsigned int v);
unsigned int YM2413Read(void);
unsigned char *YM2413GetContextPtr(void);
unsigned int YM2413GetContextSize(void);
void YM2413ValidateContext(void);

#ifdef __cplusplus
}
#endif

#endif
