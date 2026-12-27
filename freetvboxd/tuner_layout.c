#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "tuner_layout.h"

#define BUS 4
#define INPUT_BAND 5
#define PARSER_BAND 11
#define DEMODULATOR 12
#define TUNER_ADDRESS 13
#define FREQUENCY_KHZ 14
#define BANDWIDTH 16
#define LOCK_CALL 26
#define WORDS_SHOWN 35

static int shift;

static int fits(const uint32_t *module, const struct tuner_facts *facts, int candidate);
static int read_setting(const char *line, const char *name, uint32_t *value);
static void show_words(int tag, const uint32_t *module);

int tuner_layout_read_facts(const char *path, struct tuner_facts facts[TUNER_LAYOUT_TUNERS]) {
  memset(facts, 0, TUNER_LAYOUT_TUNERS * sizeof *facts);
  FILE *file = fopen(path, "r");
  if (!file) return 0;
  struct tuner_facts *current = NULL;
  char line[256];
  int found = 0;
  while (fgets(line, sizeof line, file)) {
    uint32_t value = 0;
    if (!strncmp(line, "tunerName=", 10)) current = NULL;
    if (read_setting(line, "tunerTag", &value)) {
      current = value >= 1 && value <= TUNER_LAYOUT_TUNERS ? &facts[value - 1] : NULL;
      if (current && !current->known) found++;
      if (current) current->known = 1;
    }
    if (!current) continue;
    read_setting(line, "I2Cport", &current->bus);
    read_setting(line, "inputBand", &current->input_band);
    read_setting(line, "DemodulatorAdd", &current->demodulator);
  }
  fclose(file);
  return found;
}

int tuner_layout_find(uint32_t *const modules[TUNER_LAYOUT_TUNERS],
  const struct tuner_facts facts[TUNER_LAYOUT_TUNERS]) {
  for (int candidate = 0; candidate <= TUNER_LAYOUT_SHIFT_LIMIT; candidate++) {
    int matches = 0;
    for (int i = 0; i < TUNER_LAYOUT_TUNERS; i++) {
      matches += facts[i].known && fits(modules[i], &facts[i], candidate);
    }
    if (matches == TUNER_LAYOUT_TUNERS) return candidate;
  }
  return -1;
}

void tuner_layout_use(uint32_t *const modules[TUNER_LAYOUT_TUNERS], const char *config_path) {
  struct tuner_facts facts[TUNER_LAYOUT_TUNERS];
  const int read = tuner_layout_read_facts(config_path, facts);
  const int found = tuner_layout_find(modules, facts);
  shift = found > 0 ? found : 0;
  printf("FREETVBOXD TUNER_LAYOUT SHIFT=%d FOUND=%d CONFIGURED=%d\n", shift, found >= 0, read);
  if (found == 0) return;
  for (int i = 0; i < TUNER_LAYOUT_TUNERS; i++) show_words(i + 1, modules[i]);
}

void tuner_layout_set_frequency(uint32_t *module, uint32_t kilohertz, uint32_t bandwidth_mhz) {
  module[FREQUENCY_KHZ + shift] = kilohertz;
  module[BANDWIDTH + shift] = bandwidth_mhz;
}

uint32_t tuner_layout_parser_band(const uint32_t *module) { return module[PARSER_BAND + shift]; }

uint32_t tuner_layout_bus(const uint32_t *module) { return module[BUS + shift]; }

uint32_t tuner_layout_demodulator(const uint32_t *module) { return module[DEMODULATOR + shift]; }

uint32_t tuner_layout_tuner_address(const uint32_t *module) {
  return module[TUNER_ADDRESS + shift];
}

int tuner_layout_uses_lock_call(const uint32_t *module, uint32_t lock_call) {
  return module[LOCK_CALL + shift] == lock_call;
}

static int fits(const uint32_t *module, const struct tuner_facts *facts, int candidate) {
  return module[BUS + candidate] == facts->bus &&
    module[INPUT_BAND + candidate] == facts->input_band &&
    module[PARSER_BAND + candidate] == facts->input_band + 1 &&
    module[DEMODULATOR + candidate] == facts->demodulator;
}

static int read_setting(const char *line, const char *name, uint32_t *value) {
  const size_t length = strlen(name);
  if (strncmp(line, name, length) || line[length] != '=') return 0;
  char *end = NULL;
  const unsigned long parsed = strtoul(line + length + 1, &end, 0);
  if (end == line + length + 1) return 0;
  *value = (uint32_t)parsed;
  return 1;
}

static void show_words(int tag, const uint32_t *module) {
  char text[WORDS_SHOWN * 9 + 1];
  size_t used = 0;
  for (int i = 0; i < WORDS_SHOWN && used < sizeof text; i++) {
    used += (size_t)snprintf(text + used, sizeof text - used, " %x", (unsigned)module[i]);
  }
  printf("FREETVBOXD TUNER_WORDS TAG=%d%s\n", tag, text);
}
