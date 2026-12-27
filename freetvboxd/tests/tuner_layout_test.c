#include <stdio.h>
#include <string.h>
#include "tuner_layout.h"

#define WORDS 64
#define LOCK_CALL 0x1234u

static int failures;
static uint32_t words[TUNER_LAYOUT_TUNERS][WORDS];
static uint32_t *const modules[TUNER_LAYOUT_TUNERS] = {words[0], words[1], words[2], words[3]};
static const uint32_t bus[] = {2, 3, 3, 2};
static const uint32_t band[] = {0, 1, 2, 10};
static const uint32_t demodulator[] = {0x62, 0x61, 0x63, 0x63};

static void expect(int ok, const char *what) {
  if (ok) return;
  failures++;
  printf("FAILED %s\n", what);
}

static void fill(int shift) {
  memset(words, 0, sizeof words);
  for (int i = 0; i < TUNER_LAYOUT_TUNERS; i++) {
    words[i][0] = 1;
    words[i][4 + shift] = bus[i];
    words[i][5 + shift] = band[i];
    words[i][11 + shift] = band[i] + 1;
    words[i][12 + shift] = demodulator[i];
    words[i][26 + shift] = LOCK_CALL;
  }
}

static const char *config(int tuners) {
  static const char path[] = "tuner-layout-test.cfg";
  FILE *file = fopen(path, "w");
  for (int i = 0; i < tuners; i++) {
    fprintf(file, "\n# tuner %d\ntunerName=DVBT_MXL101FS_%d\ntunerTag=%d\ntunerType=1 #\tDVB_T 1\n"
      "DriverID=1\nI2Cport=%u\ninputBand=%u\nparallelInput=0\nparserBand=5\nDemodulatorAdd=0x%x\n"
      "TunerAdd=0\n", i + 1, i + 1, i + 1, bus[i], band[i], demodulator[i]);
  }
  fclose(file);
  return path;
}

static void check_positions(int shift) {
  fill(shift);
  tuner_layout_use(modules, config(4));
  expect(tuner_layout_parser_band(modules[3]) == 11, "parser band of tuner 4");
  expect(tuner_layout_bus(modules[1]) == 3, "bus of tuner 2");
  expect(tuner_layout_demodulator(modules[0]) == 0x62, "demodulator of tuner 1");
  expect(tuner_layout_uses_lock_call(modules[2], LOCK_CALL), "lock call");
  tuner_layout_set_frequency(modules[0], 177500, 7);
  expect(words[0][14 + shift] == 177500 && words[0][16 + shift] == 7, "place of the frequency");
}

int main(void) {
  struct tuner_facts facts[TUNER_LAYOUT_TUNERS];
  expect(tuner_layout_read_facts(config(4), facts) == 4, "four tuners in the file");
  expect(facts[3].bus == 2 && facts[3].input_band == 10 && facts[3].demodulator == 0x63,
    "settings of tuner 4");
  check_positions(0);
  check_positions(7);
  fill(7);
  expect(tuner_layout_find(modules, facts) == 7, "places moved by 7");
  words[2][12 + 7] = 0;
  expect(tuner_layout_find(modules, facts) == -1, "one tuner that differs is no match");
  fill(0);
  tuner_layout_use(modules, "no-such-file.cfg");
  expect(tuner_layout_parser_band(modules[1]) == 2, "usual places without the file");
  expect(tuner_layout_read_facts(config(3), facts) == 3 &&
    tuner_layout_find(modules, facts) == -1, "three tuners are not enough");
  remove("tuner-layout-test.cfg");
  if (!failures) printf("tuner_layout_test ok\n");
  return failures ? 1 : 0;
}
