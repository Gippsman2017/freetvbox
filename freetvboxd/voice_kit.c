#include "voice_kit.h"

static struct kit_download voice_kit = KIT_DOWNLOAD(&voice_kit_spec, VOICE_KIT_DIRECTORY,
  "/var/cache/freetvbox-voice-kit", "VOICE KIT");

void voice_kit_start(void) {
  kit_start(&voice_kit);
}

void voice_kit_request(void) {
  kit_request(&voice_kit);
}

enum kit_state voice_kit_state(void) {
  return kit_state(&voice_kit);
}

int voice_kit_percent(void) {
  return kit_percent(&voice_kit);
}
