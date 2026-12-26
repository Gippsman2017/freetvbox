#ifndef FREETVBOX_UI_BANNER_MOTION_H
#define FREETVBOX_UI_BANNER_MOTION_H

#define UI_BANNER_HINTS 4
#define UI_BANNER_OPEN 1000

struct ui_banner_pose {
  int height;
  int details;
  int text_place;
  int bar_opa;
  int hint_place[UI_BANNER_HINTS];
  int hint_opa[UI_BANNER_HINTS];
};

struct ui_banner_motion_handlers {
  void (*apply)(const struct ui_banner_pose *pose);
  void (*arrived)(void);
};

void ui_banner_motion_start(const struct ui_banner_motion_handlers *handlers);
void ui_banner_motion_to(const struct ui_banner_pose *goal, int at_once);
void ui_banner_motion_stop(void);
int ui_banner_motion_running(void);
const struct ui_banner_pose *ui_banner_motion_now(void);
const struct ui_banner_pose *ui_banner_motion_goal(void);

#endif
