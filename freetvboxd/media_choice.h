#ifndef FREETVBOX_MEDIA_CHOICE_H
#define FREETVBOX_MEDIA_CHOICE_H

#include "media_session.h"

int media_choice_sound(const struct media_facts *facts, const char *last_language,
  int wants_description);
int media_choice_subtitles(const struct media_facts *facts, const char *last_language,
  int wants_hearing_impaired);
int media_choice_same_language(const char *one, const char *other);
int media_choice_forced(const struct media_track *track);
int media_choice_hearing_impaired(const struct media_track *track);
int media_choice_commentary(const struct media_track *track);
int media_choice_described(const struct media_track *track);
const char *media_choice_language(const struct media_track *track);

#endif
