#ifndef FREETVBOX_TELETEXT_H
#define FREETVBOX_TELETEXT_H

#include <stddef.h>
#include <stdint.h>

#define TELETEXT_ROWS 25
#define TELETEXT_COLUMNS 40
#define TELETEXT_ROW_TEXT (TELETEXT_COLUMNS * 3 + 1)
#define TELETEXT_CUE_TEXT 256
#define TELETEXT_PES_LIMIT 4096

typedef void (*teletext_cue_fn)(void *context, uint32_t pts, const char *text);

struct teletext_decoder {
  uint16_t pid;
  uint16_t page;
  teletext_cue_fn on_cue;
  void *context;
  unsigned char pes[TELETEXT_PES_LIMIT];
  size_t pes_used;
  size_t pes_wanted;
  int pes_open;
  uint32_t pes_pts;
  int pes_pts_known;
  uint32_t last_pts;
  int last_pts_known;
  int receiving;
  int serial;
  int english;
  uint32_t page_pts;
  unsigned pes_count;
  unsigned page_count;
  unsigned row_count;
  char rows[TELETEXT_ROWS][TELETEXT_ROW_TEXT];
};

void teletext_init(struct teletext_decoder *decoder, uint16_t pid, uint16_t page,
  teletext_cue_fn on_cue, void *context);
void teletext_take_packet(struct teletext_decoder *decoder, const unsigned char *packet);
int teletext_unhamming(unsigned char byte);

#endif
