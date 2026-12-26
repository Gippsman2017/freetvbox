#ifndef FREETVBOX_FREEVIEW_H
#define FREETVBOX_FREEVIEW_H

#include <stddef.h>
#include <stdint.h>
#include "ui.h"

#define FREEVIEW_URL_TEXT 192
#define FREEVIEW_TRIPLET_TEXT 20
#define FREEVIEW_CHANNEL_LIMIT 128
#define FREEVIEW_LISTING_LIMIT 160
#define FREEVIEW_MATCH_SECONDS 300
#define FREEVIEW_IMAGE_PREFIX "https://img-store-prod.switch.tv/"

struct freeview_channel {
  int lcn;
  char triplet[FREEVIEW_TRIPLET_TEXT];
  char logo_url[FREEVIEW_URL_TEXT];
};

struct freeview_listing {
  int64_t start;
  char title[UI_LONG_TEXT];
  char episode_image[FREEVIEW_URL_TEXT];
  char show_image[FREEVIEW_URL_TEXT];
  int season;
  int episode;
  int news;
};

int freeview_parse_channels(const char *json, struct freeview_channel *out, int limit);
const struct freeview_channel *freeview_channel_numbered(const struct freeview_channel *channels,
  int count, int lcn);
int freeview_parse_listings(const char *json, struct freeview_listing *out, int limit);
const struct freeview_listing *freeview_match(const struct freeview_listing *listings, int count,
  int64_t start, const char *title);
const char *freeview_picture_url(const struct freeview_listing *listing);
void freeview_episode_text(const struct freeview_listing *listing, char *out, size_t size);
int freeview_parse_time(const char *text, int64_t *out);
void freeview_format_time(int64_t moment, char *out, size_t size);
void freeview_title_key(const char *title, char *out, size_t size);
int freeview_titles_agree(const char *first, const char *second);
int freeview_safe_url(const char *url);

#endif
