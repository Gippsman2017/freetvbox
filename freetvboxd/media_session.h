#ifndef FREETVBOX_MEDIA_SESSION_H
#define FREETVBOX_MEDIA_SESSION_H

#include <stddef.h>
#include <stdint.h>
#include "media_places.h"

#define MEDIA_TITLE_LIMIT 256
#define MEDIA_TRACK_LIMIT 16
#define MEDIA_SUBTITLE_LIMIT 32
#define MEDIA_SUBTITLE_FILE 100
#define MEDIA_REFUSAL_LIMIT 24

struct media_track {
  char codec[16];
  char language[8];
  char title[64];
  int channels;
  int plays;
  int described;
  int first_choice;
  int forced;
  int hearing_impaired;
  int commentary;
};

struct media_facts {
  char name[MEDIA_NAME_LIMIT];
  enum media_kind kind;
  int plays;
  char refusal[MEDIA_REFUSAL_LIMIT];
  unsigned length_ms;
  char title[MEDIA_TITLE_LIMIT];
  char artist[MEDIA_TITLE_LIMIT];
  char album[MEDIA_TITLE_LIMIT];
  char station[MEDIA_TITLE_LIMIT];
  char video_codec[16];
  int width;
  int height;
  int waits_for_box_test;
  int first_audio;
  struct media_track audio[MEDIA_TRACK_LIMIT];
  int audio_count;
  struct media_track subtitles[MEDIA_SUBTITLE_LIMIT];
  int subtitle_count;
  int subtitle_file;
  char subtitle_address[MEDIA_ADDRESS_LIMIT];
};

struct media_session_view {
  unsigned id;
  unsigned run;
  char place[MEDIA_PLACE_ID];
  char path[MEDIA_PATH_LIMIT];
  int64_t bytes;
  struct media_facts facts;
  int audio;
  int subtitle;
  int first_subtitle;
  unsigned start_ms;
  int started;
  unsigned last_key_ms;
  int last_key_known;
  int sent_all;
  int failed;
  int place_gone;
  char name[MEDIA_NAME_LIMIT];
};

int media_facts_read(const char *text, struct media_facts *facts);
int media_facts_unopened(const struct media_facts *facts);
enum media_answer media_session_facts(const char *place, const char *path,
  struct media_facts *facts, int64_t *bytes);
enum media_answer media_session_open(const char *place, const char *path, int video_allowed,
  unsigned *id, struct media_facts *facts);
int media_position_known(unsigned position_ms, unsigned length_ms);
int media_session_read(unsigned id, struct media_session_view *view);
void media_session_choose(unsigned id, int audio, int subtitle);
unsigned media_session_next_run(unsigned id);
int media_session_stream(int client, unsigned id, unsigned run, int64_t from_ms,
  int64_t after_ms);
void media_session_forget_last_key(unsigned id);
void media_session_cut(unsigned id);
void media_session_close(unsigned id);

#endif
