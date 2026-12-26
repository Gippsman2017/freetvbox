#ifndef FREETVBOX_WEB_API_H
#define FREETVBOX_WEB_API_H

#include "../freetvboxd/cjson/cJSON.h"
#include "upstream.h"

struct api_config {
  struct upstream tvheadend;
  struct upstream freetvboxd;
  struct upstream freetvboxd_screen;
  struct upstream freetvboxd_control;
  char disk_path[256];
  char data_dir[256];
  char recordings_root[256];
  char lengths_file[256];
  char games_dir[256];
  char box_dir[256];
};

struct web_asset {
  const char *path;
  const char *type;
  const unsigned char *data;
  unsigned long size;
  const unsigned char *gzip_data;
  unsigned long gzip_size;
  const char *etag;
};

extern const struct web_asset web_assets[];
extern const unsigned long web_asset_count;

void api_configure(const struct api_config *config);
int api_handle(int client);
void connection_leave_page_pool(void);
int api_relay_json(int client, int failed, struct upstream_response *response);
cJSON *api_disk_json(void);

#endif
