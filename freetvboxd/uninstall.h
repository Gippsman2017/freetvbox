#ifndef FREETVBOX_UNINSTALL_H
#define FREETVBOX_UNINSTALL_H

#include <stddef.h>

#define UNINSTALL_HOME "/root/freetvbox"
#define UNINSTALL_SCRIPT UNINSTALL_HOME "/uninstall.sh"
#define UNINSTALL_REQUESTED_FILE UNINSTALL_HOME "/uninstall/requested"
#define UNINSTALL_CANCELLED_FILE UNINSTALL_HOME "/uninstall/cancelled"
#define UNINSTALL_RAM_NOTE_FILE "/tmp/freetvbox-uninstall-cancelled"
#define UNINSTALL_SCREEN_COPY UNINSTALL_HOME "/uninstall-screen"
#define UNINSTALL_SCREEN_SPARE_BYTES 65536
#define UNINSTALL_MESSAGE_TEXT 320
#define UNINSTALL_BOOT_TOKEN "uninstall_boot"
#define UNINSTALL_SCRIPT_VERSION_LINE "\nuninstall_script_version=2\n"

enum uninstall_stage {
  UNINSTALL_CLOSED,
  UNINSTALL_READING,
  UNINSTALL_NEEDS_COMPUTER,
  UNINSTALL_BLOCKED,
  UNINSTALL_READY,
  UNINSTALL_REQUESTING,
  UNINSTALL_REFUSED,
  UNINSTALL_RESTARTING,
  UNINSTALL_CANCELLED_NOTE,
};

struct uninstall_summary {
  long fetch_recordings;
  long set_aside;
  long kept_recordings;
  long freetvbox_recordings;
  double freetvbox_bytes;
};

struct uninstall_view {
  unsigned generation;
  enum uninstall_stage stage;
  struct uninstall_summary summary;
  char message[UNINSTALL_MESSAGE_TEXT];
};

typedef int (*uninstall_busy_fn)(char *reason, size_t size);

void uninstall_set_busy_source(uninstall_busy_fn busy);
void uninstall_start(void);
void uninstall_show_cancelled_note(void);
void uninstall_open(void);
void uninstall_confirm(int keep);
void uninstall_close(void);
int uninstall_flow_open(void);
void uninstall_copy(struct uninstall_view *out);
int uninstall_requested(void);
int uninstall_take_cancelled_note(char *text, size_t size);

int uninstall_parse_summary(const char *text, struct uninstall_summary *out);
int uninstall_parse_refusal(const char *output, char *message, size_t size);
#define UNINSTALL_EXPIRY_PAUSE_SECONDS 120

int uninstall_expiry_paused(enum uninstall_stage stage, long long since, long long now);
int uninstall_screen_fits(double free_bytes, double program_bytes);
const char *uninstall_level(int keep);
int uninstall_script_current(const char *script_text);
int uninstall_boot_files_ready(const char *boot_text, const char *good_text, int script_present);

#endif
