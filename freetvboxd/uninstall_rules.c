#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "uninstall.h"

static const char *value_after(const char *text, const char *key);
static void copy_line(const char *start, char *out, size_t size);

int uninstall_parse_summary(const char *text, struct uninstall_summary *out) {
  memset(out, 0, sizeof *out);
  if (!text) return -1;
  const char *fetch = value_after(text, "fetch_recordings=");
  const char *freetvbox = value_after(text, "freetvbox_recordings=");
  if (!fetch || !freetvbox) return -1;
  out->fetch_recordings = strtol(fetch, NULL, 10);
  out->freetvbox_recordings = strtol(freetvbox, NULL, 10);
  const char *aside = value_after(text, "set_aside=");
  if (aside) out->set_aside = strtol(aside, NULL, 10);
  const char *kept = value_after(text, "kept_recordings=");
  if (kept) out->kept_recordings = strtol(kept, NULL, 10);
  const char *bytes = value_after(text, "freetvbox_bytes=");
  if (bytes) out->freetvbox_bytes = strtod(bytes, NULL);
  return 0;
}

int uninstall_parse_refusal(const char *output, char *message, size_t size) {
  if (size) message[0] = 0;
  if (!output) return 0;
  const char *refused = value_after(output, "REFUSED ");
  if (!refused) refused = value_after(output, "blocked=");
  if (!refused) return 0;
  copy_line(refused, message, size);
  return 1;
}

int uninstall_script_current(const char *script_text) {
  return script_text && strstr(script_text, UNINSTALL_SCRIPT_VERSION_LINE) != NULL;
}

const char *uninstall_level(int keep) {
  return keep ? "a" : "b";
}

int uninstall_boot_files_ready(const char *boot_text, const char *good_text, int script_present) {
  return script_present && boot_text && good_text && strstr(boot_text, UNINSTALL_BOOT_TOKEN) &&
    strstr(good_text, UNINSTALL_BOOT_TOKEN);
}

int uninstall_expiry_paused(enum uninstall_stage stage, long long since, long long now) {
  const int ours = stage == UNINSTALL_REQUESTING || stage == UNINSTALL_RESTARTING;
  return ours && now - since < UNINSTALL_EXPIRY_PAUSE_SECONDS;
}

int uninstall_screen_fits(double free_bytes, double program_bytes) {
  return program_bytes > 0 && free_bytes >= 2 * program_bytes + UNINSTALL_SCREEN_SPARE_BYTES;
}

static const char *value_after(const char *text, const char *key) {
  const size_t length = strlen(key);
  for (const char *line = text; line && *line; line = strchr(line, '\n')) {
    if (*line == '\n') line++;
    if (!strncmp(line, key, length)) return line + length;
  }
  return NULL;
}

static void copy_line(const char *start, char *out, size_t size) {
  if (!size) return;
  size_t length = strcspn(start, "\n");
  if (length >= size) length = size - 1;
  memcpy(out, start, length);
  out[length] = 0;
}
