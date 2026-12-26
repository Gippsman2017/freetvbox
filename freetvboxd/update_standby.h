#ifndef FREETVBOX_UPDATE_STANDBY_H
#define FREETVBOX_UPDATE_STANDBY_H

#ifndef UPDATE_RESUME_STANDBY_FILE
#define UPDATE_RESUME_STANDBY_FILE "/tmp/sda1/freetvbox/standby.resume"
#endif

typedef int (*update_standby_answer_fn)(void);

void update_standby_start(update_standby_answer_fn standing_by,
  update_standby_answer_fn restart_expected);
int update_standby_resume_wanted(void);
void update_standby_boot_done(void);
void update_standby_sync(void);
void update_standby_keep_for_restart(void);

#endif
