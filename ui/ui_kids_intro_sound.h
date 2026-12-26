#ifndef FREETVBOX_UI_KIDS_INTRO_SOUND_H
#define FREETVBOX_UI_KIDS_INTRO_SOUND_H

enum ui_kids_sound {
  UI_KIDS_SOUND_NONE,
  UI_KIDS_SOUND_OPENS,
  UI_KIDS_SOUND_READY,
  UI_KIDS_SOUND_PLAYS,
};

struct ui_kids_intro_sound {
  int (*prepare)(const char *animation);
  void (*start)(void);
  enum ui_kids_sound (*state)(int *starts_in_ms);
  void (*stop)(void);
};

#endif
