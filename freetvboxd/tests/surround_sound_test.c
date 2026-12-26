#include <stdio.h>
#include <string.h>
#include "surround_sound.h"

static int failures;

static void expect(int condition, const char *name) {
  if (condition) return;
  printf("FAIL %s\n", name);
  failures++;
}

int main(void) {
  const struct surround_sound_modes automatic = surround_sound_modes(UI_SURROUND_AUTOMATIC);
  expect(automatic.hdmi == 0, "Automatic asks HDMI for the compressed stream (yxapi mode 0)");
  expect(automatic.spdif == 1, "Automatic keeps the optical output on passthrough (spdif_mode 1)");
  const struct surround_sound_modes stereo = surround_sound_modes(UI_SURROUND_STEREO_ONLY);
  expect(stereo.hdmi == 1, "Stereo only sends PCM on HDMI (yxapi mode 1)");
  expect(stereo.spdif == 2, "Stereo only decodes for the optical output (spdif_mode 2)");
  const struct surround_sound_modes unknown = surround_sound_modes(UI_SURROUND_COUNT);
  expect(unknown.hdmi == automatic.hdmi && unknown.spdif == automatic.spdif,
    "an unknown choice uses Automatic");
  expect(!strcmp(surround_sound_name(UI_SURROUND_STEREO_ONLY), "stereo_only"), "log name");
  expect(!strcmp(surround_sound_name(UI_SURROUND_AUTOMATIC), "automatic"), "log name");
  if (failures) return 1;
  printf("surround sound tests passed\n");
  return 0;
}
