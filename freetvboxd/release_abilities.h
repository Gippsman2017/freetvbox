#ifndef FREETVBOX_RELEASE_ABILITIES_H
#define FREETVBOX_RELEASE_ABILITIES_H

#define RELEASE_ABILITY_KIDS_MENU "kids-menu"

struct release_paths {
  const char *abilities;
  const char *previous_version;
  const char *previous_abilities;
  const char *unsettled_boots;
  const char *trial;
};

extern const struct release_paths release_paths_on_box;

int release_abilities_write(const struct release_paths *paths, const char *version,
  int kids_menu);
int release_previous_lacks(const struct release_paths *paths, const char *ability);
int release_trial_holds_kids_menu(const struct release_paths *paths);
int release_drop_short_boots(const struct release_paths *paths);

#endif
