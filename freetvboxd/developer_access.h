#ifndef FREETVBOX_DEVELOPER_ACCESS_H
#define FREETVBOX_DEVELOPER_ACCESS_H

#include <stddef.h>

#define DEVELOPER_KEYS_LIMIT 16
#define DEVELOPER_KEY_LINE_LIMIT 4096
#define DEVELOPER_NAME_LIMIT 48
#define DEVELOPER_ID_HEX 16
#define DEVELOPER_COMPUTERS_LIMIT 16
#define DEVELOPER_ADDRESS_LIMIT 40

enum developer_add_result {
  DEVELOPER_ADDED,
  DEVELOPER_ALREADY_ADDED,
  DEVELOPER_INVALID_KEY,
  DEVELOPER_TOO_MANY,
  DEVELOPER_MODE_OFF,
  DEVELOPER_NOT_READY,
  DEVELOPER_SAVE_FAILED,
};

enum developer_remove_result {
  DEVELOPER_REMOVED,
  DEVELOPER_NOT_FOUND,
  DEVELOPER_REMOVE_FAILED,
};

struct developer_computer {
  char id[DEVELOPER_ID_HEX + 1];
  char name[DEVELOPER_NAME_LIMIT + 1];
  char address[DEVELOPER_ADDRESS_LIMIT];
  long added;
};

struct developer_state {
  int enabled;
  int ready;
  int applied;
  int key_count;
  unsigned generation;
};

void developer_access_start(const char *data_directory, const char *authorized_keys_path);
void developer_access_state(struct developer_state *state);
int developer_access_set_enabled(int enabled);
enum developer_add_result developer_access_add(const char *key_text, const char *fallback_name);
enum developer_add_result developer_access_add_computer(const char *key_text,
  const char *name, const char *address);
int developer_access_computers(struct developer_computer *out, int limit);
enum developer_remove_result developer_access_remove_computer(const char *id);
enum developer_remove_result developer_access_remove(const char *id);
int developer_access_clear(void);
int developer_access_forget_all(void);
char *developer_access_json(void);
void developer_access_status_json(char *out, size_t size);

#endif
