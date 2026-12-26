#ifndef FREETVBOX_WEB_SETTINGS_UNLOCKS_H
#define FREETVBOX_WEB_SETTINGS_UNLOCKS_H

#define SETTINGS_UNLOCK_SECONDS 600
#define SETTINGS_UNLOCK_DEVICES 32
#define SETTINGS_UNLOCK_PIN_ID 24
#define SETTINGS_UNLOCK_VISIT 40

void settings_unlocks_add(const char *token, const char *visit, const char *pin_id, long now);
int settings_unlocks_held(const char *token, const char *visit, const char *pin_id, long now);
void settings_unlocks_extend(const char *token, const char *visit, long now);
void settings_unlocks_drop(const char *token, const char *visit);
void settings_unlocks_drop_device(const char *token);

#endif
