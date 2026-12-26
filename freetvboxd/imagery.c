#include <dirent.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "lodepng/lodepng.h"
#include "ui.h"
#include "child_limits.h"
#include "freeview.h"
#include "imagery.h"
#include "kids_pictures.h"
#include "ui_kids.h"
#include "logo_cache.h"
#include "picture.h"

#define IMAGERY_DIRECTORY "/tmp/sda1/freetvbox/imagery"
#define ALPINE_ROOT "/tmp/sda1/freetvbox/alpine"
#define WORK_IN_ALPINE "/tmp/freetvbox-imagery"
#define WORK_ON_HOST ALPINE_ROOT WORK_IN_ALPINE
#define CHROOT_COMMAND "/sbin/chroot"
#define CURL_COMMAND "/usr/bin/curl"
#define DJPEG_COMMAND "/usr/bin/djpeg"
#define CHANNELS_FILE IMAGERY_DIRECTORY "/channels.cache"
#define FREEVIEW_API "https://fvau-api-prod.switch.tv/content/v1"
#define FREEVIEW_REGION "region_nsw_sydney"
#define LISTING_QUERY "&sort=start&related_entity_types=episodes.images,shows.images" \
  "&related_levels=2&include_related=1&expand_related=full&limit=100&offset=0"
#define CHANNEL_QUERY "?limit=100&offset=0&related_entity_types=images&include_related=1" \
  "&expand_related=full"
#define CLOCK_SET_AFTER 1577836800
#define WEEK_SECONDS (7 * 86400)
#define PICTURE_KEEP_SECONDS (2 * 86400)
#define PICTURE_CACHE_FILES 40
#define STAMP_BYTES ((long)sizeof(int64_t))
#define WINDOW_SECONDS (12 * 3600)
#define WINDOW_FRESH_SECONDS (6 * 3600)
#define WINDOW_SLOTS 4
#define RETRY_SECONDS 120
#define IDLE_SECONDS 60
#define FETCH_SECONDS "30"
#define JSON_BYTES (4L * 1024 * 1024)
#define PNG_BYTES (2L * 1024 * 1024)
#define JPEG_BYTES (8L * 1024 * 1024)
#define PPM_BYTES (24L * 1024 * 1024)
#define PNG_SIDE_LIMIT 4096
#define LOGO_LIMIT 64
#define PATH_TEXT 256
#define URL_TEXT 512
#define ARGUMENT_LIMIT 16
#define GAME_ART_DECODE_SECONDS 10
#define CHILD_POLL_MS 20
#define GUIDE_WIDTH ui_px(UI_LOGO_GUIDE_WIDTH)
#define GUIDE_HEIGHT ui_px(UI_LOGO_GUIDE_HEIGHT)
#define ROW_WIDTH ui_px(UI_LOGO_ROW_WIDTH)
#define ROW_HEIGHT ui_px(UI_LOGO_ROW_HEIGHT)
#define SHEET_WIDTH ui_px(UI_LOGO_SHEET_WIDTH)
#define SHEET_HEIGHT ui_px(UI_LOGO_SHEET_HEIGHT)
#define LARGE_LOGO_WIDTH ui_px(UI_LOGO_LARGE_WIDTH)
#define LARGE_LOGO_HEIGHT ui_px(UI_LOGO_LARGE_HEIGHT)
#define PICTURE_WIDTH ui_px(UI_PICTURE_WIDTH)
#define PICTURE_HEIGHT ui_px(UI_PICTURE_HEIGHT)
#define GUIDE_PIXELS (GUIDE_WIDTH * GUIDE_HEIGHT)
#define ROW_PIXELS (ROW_WIDTH * ROW_HEIGHT)
#define LOGO_BYTES ((size_t)(GUIDE_PIXELS + ROW_PIXELS + SHEET_WIDTH * SHEET_HEIGHT) * 4)
#define PICTURE_BYTES ((size_t)(PICTURE_WIDTH * PICTURE_HEIGHT) * 4)
#define LARGE_LOGO_BYTES ((size_t)(LARGE_LOGO_WIDTH * LARGE_LOGO_HEIGHT) * 4)
#define LOGO_PIXELS_MAX (UI_SHARP_PIXELS(UI_LOGO_GUIDE_WIDTH, UI_LOGO_GUIDE_HEIGHT) + \
  UI_SHARP_PIXELS(UI_LOGO_ROW_WIDTH, UI_LOGO_ROW_HEIGHT) + \
  UI_SHARP_PIXELS(UI_LOGO_SHEET_WIDTH, UI_LOGO_SHEET_HEIGHT))
#define PICTURE_PIXELS_MAX UI_SHARP_PIXELS(UI_PICTURE_WIDTH, UI_PICTURE_HEIGHT)
#define LARGE_LOGO_PIXELS_MAX UI_SHARP_PIXELS(UI_LOGO_LARGE_WIDTH, UI_LOGO_LARGE_HEIGHT)

struct logo_pixels {
  int number;
  uint32_t pixels[LOGO_PIXELS_MAX];
};

struct programme_request {
  uint32_t event_id;
  int channel_number;
  int64_t start;
  int64_t stop;
  char title[UI_LONG_TEXT];
};

struct listing_window {
  char triplet[FREEVIEW_TRIPLET_TEXT];
  int64_t start;
  time_t fetched;
  int count;
  struct freeview_listing listings[FREEVIEW_LISTING_LIMIT];
};

static pthread_mutex_t imagery_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t imagery_wake = PTHREAD_COND_INITIALIZER;
static int logos_wanted;
static int pictures_wanted;
static time_t next_logo_check;
static struct programme_request request;
static int request_pending;
static struct programme_request series_request;
static int series_request_pending;
static unsigned series_pictures_saved;
static unsigned series_pictures_applied;
static struct logo_pixels staged_logos[LOGO_LIMIT];
static int staged_logo_count;
static unsigned logos_generation;
static uint32_t staged_picture[PICTURE_PIXELS_MAX];
static uint32_t staged_fallback[LARGE_LOGO_PIXELS_MAX];
static struct ui_programme_details staged_details;
static unsigned details_generation;

static struct logo_pixels shown_logos[LOGO_LIMIT];
static struct ui_channel_logo shown_logo_list[LOGO_LIMIT];
static unsigned logos_applied;
static uint32_t shown_picture[PICTURE_PIXELS_MAX];
static uint32_t shown_fallback[LARGE_LOGO_PIXELS_MAX];
static struct ui_programme_details shown_details;
static unsigned details_applied;

static struct freeview_channel channels[FREEVIEW_CHANNEL_LIMIT];
static int channel_count;
static time_t channels_loaded;
static struct logo_pixels worker_logos[LOGO_LIMIT];
static struct listing_window windows[WINDOW_SLOTS];
static uint32_t worker_picture[PICTURE_PIXELS_MAX];
static uint32_t worker_fallback[LARGE_LOGO_PIXELS_MAX];

static void *imagery_thread(void *argument);
static int work_due(void);
static void answer_pending_request(void);
static void refresh_logos(void);
static int logos_still_wanted(void);
static void publish_logos(const struct logo_pixels *logos, int count);
static void answer_request(const struct programme_request *wanted);
static void answer_series_request(void);
static void save_series_picture(const struct programme_request *wanted);
static void publish_details(uint32_t event_id, const char *episode, const uint32_t *picture,
  const uint32_t *fallback_logo, int finished);
static const struct freeview_listing *listing_of(const struct programme_request *wanted,
  const struct freeview_channel **channel);
static int fallback_logo_of(const struct freeview_channel *channel, uint32_t *out);
static int load_channels(void);
static int fetch_channels(void);
static int read_channels_file(void);
static int load_logo(const struct freeview_channel *channel, struct logo_pixels *out);
static int download_logo(const char *url, struct picture *out);
static void scale_logo(const struct picture *source, uint32_t *out);
static const struct freeview_listing *find_listing(const char *triplet, int64_t start,
  const char *title);
static const struct listing_window *window_listings(const char *triplet, int64_t start);
static struct listing_window *window_slot(const char *triplet, int64_t start);
static int fetch_window(struct listing_window *window, const char *triplet, int64_t start);
static int load_picture(const char *url, int64_t stop, uint32_t *out);
static int download_picture(const char *url, uint32_t *out);
static int decode_jpeg(const char *jpeg_path, uint32_t *out);
static int read_jpeg(const char *jpeg_path, int wanted_width, int wanted_height,
  struct picture *out);
static void prune_pictures(void);
static int oldest_picture(char *out, size_t size, int *count);
static int fetch(const char *url, const char *name, long limit);
static int run_in_alpine(const char *const *arguments);
static int run_in_alpine_for(const char *const *arguments, int limit_seconds);
static void run_limited_tool(char *const *argv, char *const *environment);
static int wait_for_child(pid_t child, int limit_seconds, int *status);
static int clock_set(void);
static int valid_triplet(const char *triplet);
static void cache_path(const char *kind, const char *url, char *out, size_t size);
static void work_paths(const char *name, char *in_alpine, char *on_host);
static unsigned char *read_file(const char *path, long limit, size_t *size);
static int write_stamped(const char *path, int64_t stamp, const void *data, size_t size);
static int read_stamped(const char *path, int64_t *stamp, void *out, size_t size);
static int read_stamp(const char *path, int64_t *stamp);
static void raise_stamp(const char *path, int64_t stamp);

int imagery_start(int channel_logos, int programme_pictures) {
  mkdir(IMAGERY_DIRECTORY, 0755);
  mkdir(WORK_ON_HOST, 0755);
  logos_wanted = channel_logos != 0;
  pictures_wanted = programme_pictures != 0;
  pthread_t thread;
  if (pthread_create(&thread, NULL, imagery_thread, NULL)) return 1;
  pthread_detach(thread);
  return 0;
}

void imagery_set_channel_logos(int enabled) {
  pthread_mutex_lock(&imagery_lock);
  logos_wanted = enabled != 0;
  next_logo_check = 0;
  if (!logos_wanted) {
    staged_logo_count = 0;
    logos_generation++;
  }
  pthread_cond_signal(&imagery_wake);
  pthread_mutex_unlock(&imagery_lock);
}

void imagery_set_programme_pictures(int enabled) {
  pthread_mutex_lock(&imagery_lock);
  pictures_wanted = enabled != 0;
  if (!pictures_wanted) {
    request_pending = 0;
    memset(&staged_details, 0, sizeof staged_details);
    details_generation++;
  }
  pthread_mutex_unlock(&imagery_lock);
}

void imagery_request_programme(uint32_t event_id, int channel_number, int64_t start, int64_t stop,
  const char *title) {
  pthread_mutex_lock(&imagery_lock);
  if (pictures_wanted) {
    request.event_id = event_id;
    request.channel_number = channel_number;
    request.start = start;
    request.stop = stop;
    snprintf(request.title, sizeof request.title, "%s", title);
    request_pending = 1;
    pthread_cond_signal(&imagery_wake);
  }
  pthread_mutex_unlock(&imagery_lock);
}

void imagery_request_series_picture(int channel_number, int64_t start, int64_t stop,
  const char *title) {
  pthread_mutex_lock(&imagery_lock);
  if (pictures_wanted && !series_request_pending) {
    series_request.channel_number = channel_number;
    series_request.start = start;
    series_request.stop = stop;
    snprintf(series_request.title, sizeof series_request.title, "%s", title);
    series_request_pending = 1;
    pthread_cond_signal(&imagery_wake);
  }
  pthread_mutex_unlock(&imagery_lock);
}

void imagery_apply(void) {
  int logos_changed = 0;
  int series_changed = 0;
  int details_changed = 0;
  int logo_count = 0;
  pthread_mutex_lock(&imagery_lock);
  if (logos_generation != logos_applied) {
    logo_count = staged_logo_count;
    memcpy(shown_logos, staged_logos, sizeof shown_logos[0] * (size_t)logo_count);
    logos_applied = logos_generation;
    logos_changed = 1;
  }
  if (details_generation != details_applied) {
    shown_details = staged_details;
    if (staged_details.picture) memcpy(shown_picture, staged_picture, PICTURE_BYTES);
    shown_details.picture = staged_details.picture ? shown_picture : NULL;
    if (staged_details.fallback_logo) memcpy(shown_fallback, staged_fallback, LARGE_LOGO_BYTES);
    shown_details.fallback_logo = staged_details.fallback_logo ? shown_fallback : NULL;
    details_applied = details_generation;
    details_changed = 1;
  }
  series_changed = series_pictures_saved != series_pictures_applied;
  series_pictures_applied = series_pictures_saved;
  pthread_mutex_unlock(&imagery_lock);
  if (series_changed) ui_kids_pictures_changed();
  if (logos_changed) {
    for (int i = 0; i < logo_count; i++) {
      const uint32_t *pixels = shown_logos[i].pixels;
      shown_logo_list[i].number = shown_logos[i].number;
      shown_logo_list[i].guide = pixels;
      shown_logo_list[i].row = pixels + GUIDE_PIXELS;
      shown_logo_list[i].sheet = pixels + GUIDE_PIXELS + ROW_PIXELS;
    }
    ui_set_channel_logos(shown_logo_list, logo_count);
  }
  if (details_changed) ui_set_programme_details(&shown_details);
}

static void *imagery_thread(void *argument) {
  (void)argument;
  prune_pictures();
  for (;;) {
    pthread_mutex_lock(&imagery_lock);
    while (!work_due()) {
      struct timespec until;
      clock_gettime(CLOCK_REALTIME, &until);
      until.tv_sec += IDLE_SECONDS;
      pthread_cond_timedwait(&imagery_wake, &imagery_lock, &until);
    }
    const int logos_due = logos_wanted && time(NULL) >= next_logo_check;
    pthread_mutex_unlock(&imagery_lock);
    answer_pending_request();
    answer_series_request();
    if (logos_due) refresh_logos();
  }
  return NULL;
}

static void answer_pending_request(void) {
  pthread_mutex_lock(&imagery_lock);
  const int has_request = pictures_wanted && request_pending;
  const struct programme_request taken = request;
  request_pending = 0;
  pthread_mutex_unlock(&imagery_lock);
  if (has_request) answer_request(&taken);
}

static int work_due(void) {
  return (pictures_wanted && (request_pending || series_request_pending)) ||
    (logos_wanted && time(NULL) >= next_logo_check);
}

static void refresh_logos(void) {
  int count = 0;
  int failed = load_channels();
  if (!failed) logo_cache_remove_unlisted(IMAGERY_DIRECTORY, channels, channel_count);
  for (int i = 0; !failed && i < channel_count && count < LOGO_LIMIT; i++) {
    const struct freeview_channel *channel = &channels[i];
    if (!channel->logo_url[0]) continue;
    if (!logos_still_wanted()) return;
    answer_pending_request();
    if (load_logo(channel, &worker_logos[count])) failed = 1;
    else count++;
  }
  publish_logos(worker_logos, count);
  pthread_mutex_lock(&imagery_lock);
  next_logo_check = time(NULL) + (failed ? RETRY_SECONDS : WEEK_SECONDS);
  pthread_mutex_unlock(&imagery_lock);
  printf("FREETVBOXD IMAGERY LOGOS=%d FAILED=%d\n", count, failed);
}

static int logos_still_wanted(void) {
  pthread_mutex_lock(&imagery_lock);
  const int wanted = logos_wanted;
  pthread_mutex_unlock(&imagery_lock);
  return wanted;
}

static void publish_logos(const struct logo_pixels *logos, int count) {
  pthread_mutex_lock(&imagery_lock);
  if (logos_wanted) {
    memcpy(staged_logos, logos, sizeof staged_logos[0] * (size_t)count);
    staged_logo_count = count;
    logos_generation++;
  }
  pthread_mutex_unlock(&imagery_lock);
}

static void answer_request(const struct programme_request *wanted) {
  const struct freeview_channel *channel = NULL;
  const struct freeview_listing *listing = listing_of(wanted, &channel);
  printf("FREETVBOXD IMAGERY PROGRAMME EVENT=%u MATCHED=%d\n", wanted->event_id, listing != NULL);
  char episode[UI_TEXT] = "";
  if (listing) freeview_episode_text(listing, episode, sizeof episode);
  const char *url = listing ? freeview_picture_url(listing) : NULL;
  if (url && episode[0]) publish_details(wanted->event_id, episode, NULL, NULL, 0);
  if (url && !load_picture(url, wanted->stop, worker_picture)) {
    publish_details(wanted->event_id, episode, worker_picture, NULL, 1);
    return;
  }
  const int has_fallback = channel && !fallback_logo_of(channel, worker_fallback);
  publish_details(wanted->event_id, episode, NULL, has_fallback ? worker_fallback : NULL, 1);
}

static void answer_series_request(void) {
  pthread_mutex_lock(&imagery_lock);
  const int has_request = pictures_wanted && series_request_pending;
  const struct programme_request taken = series_request;
  series_request_pending = 0;
  pthread_mutex_unlock(&imagery_lock);
  if (has_request) save_series_picture(&taken);
}

static void save_series_picture(const struct programme_request *wanted) {
  const struct freeview_channel *channel = NULL;
  const struct freeview_listing *listing = listing_of(wanted, &channel);
  const char *url = listing ? freeview_picture_url(listing) : NULL;
  char in_alpine[PATH_TEXT];
  char on_host[PATH_TEXT];
  work_paths("series.jpg", in_alpine, on_host);
  struct picture source;
  const int fetched = url && !fetch(url, "series.jpg", JPEG_BYTES);
  const int read = fetched &&
    !read_jpeg(in_alpine, KIDS_PICTURE_WIDTH, KIDS_PICTURE_HEIGHT, &source);
  if (fetched) unlink(on_host);
  int saved = 0;
  if (read) {
    static uint32_t pixels[KIDS_PICTURE_PIXELS];
    picture_cover(&source, pixels, KIDS_PICTURE_WIDTH, KIDS_PICTURE_HEIGHT);
    picture_free(&source);
    saved = !kids_picture_save(wanted->title, pixels);
  }
  pthread_mutex_lock(&imagery_lock);
  series_pictures_saved += (unsigned)saved;
  pthread_mutex_unlock(&imagery_lock);
  printf("FREETVBOXD KIDS PICTURE MATCHED=%d SAVED=%d\n", listing != NULL, saved);
}

static const struct freeview_listing *listing_of(const struct programme_request *wanted,
  const struct freeview_channel **channel) {
  if (load_channels()) return NULL;
  *channel = freeview_channel_numbered(channels, channel_count, wanted->channel_number);
  return *channel ? find_listing((*channel)->triplet, wanted->start, wanted->title) : NULL;
}

static int fallback_logo_of(const struct freeview_channel *channel, uint32_t *out) {
  if (!channel->logo_url[0] || !logos_still_wanted()) return 1;
  char path[PATH_TEXT];
  cache_path("logo-large", channel->logo_url, path, sizeof path);
  int64_t saved_at = 0;
  const int cached = !read_stamped(path, &saved_at, out, LARGE_LOGO_BYTES);
  if (cached && time(NULL) - saved_at < WEEK_SECONDS) return 0;
  struct picture source;
  if (!clock_set() || download_logo(channel->logo_url, &source)) return !cached;
  picture_contain(&source, out, LARGE_LOGO_WIDTH, LARGE_LOGO_HEIGHT);
  picture_free(&source);
  write_stamped(path, time(NULL), out, LARGE_LOGO_BYTES);
  return 0;
}

static void publish_details(uint32_t event_id, const char *episode, const uint32_t *picture,
  const uint32_t *fallback_logo, int finished) {
  pthread_mutex_lock(&imagery_lock);
  if (pictures_wanted) {
    staged_details.event_id = event_id;
    snprintf(staged_details.episode, sizeof staged_details.episode, "%s", episode);
    if (picture) memcpy(staged_picture, picture, PICTURE_BYTES);
    staged_details.picture = picture ? staged_picture : NULL;
    if (fallback_logo) memcpy(staged_fallback, fallback_logo, LARGE_LOGO_BYTES);
    staged_details.fallback_logo = fallback_logo ? staged_fallback : NULL;
    staged_details.finished = finished;
    details_generation++;
  }
  pthread_mutex_unlock(&imagery_lock);
}

static int load_channels(void) {
  const time_t now = time(NULL);
  if (channel_count && now - channels_loaded < WEEK_SECONDS) return 0;
  int64_t saved_at = 0;
  const int fresh = !read_stamp(CHANNELS_FILE, &saved_at) && now - saved_at < WEEK_SECONDS;
  if (fresh && !read_channels_file()) return 0;
  if (!fetch_channels()) return read_channels_file();
  const int failed = read_channels_file();
  if (!failed) channels_loaded = now - WEEK_SECONDS + RETRY_SECONDS;
  return failed;
}

static int fetch_channels(void) {
  if (!clock_set()) return 1;
  char in_alpine[PATH_TEXT];
  char on_host[PATH_TEXT];
  work_paths("channels.json", in_alpine, on_host);
  const char *url = FREEVIEW_API "/channels/region/" FREEVIEW_REGION CHANNEL_QUERY;
  if (fetch(url, "channels.json", JSON_BYTES)) return 1;
  size_t size = 0;
  char *json = (char *)read_file(on_host, JSON_BYTES, &size);
  unlink(on_host);
  static struct freeview_channel parsed[FREEVIEW_CHANNEL_LIMIT];
  const int count = json ? freeview_parse_channels(json, parsed, FREEVIEW_CHANNEL_LIMIT) : 0;
  const int saved = count > 0 && !write_stamped(CHANNELS_FILE, time(NULL), json, size);
  free(json);
  printf("FREETVBOXD IMAGERY CHANNELS=%d SAVED=%d\n", count, saved);
  return !saved;
}

static int read_channels_file(void) {
  size_t size = 0;
  unsigned char *data = read_file(CHANNELS_FILE, JSON_BYTES + STAMP_BYTES, &size);
  if (!data || size <= (size_t)STAMP_BYTES) {
    free(data);
    return 1;
  }
  int64_t saved_at = 0;
  memcpy(&saved_at, data, sizeof saved_at);
  channel_count = freeview_parse_channels((const char *)data + STAMP_BYTES, channels,
    FREEVIEW_CHANNEL_LIMIT);
  channels_loaded = saved_at < time(NULL) ? (time_t)saved_at : time(NULL);
  free(data);
  return channel_count == 0;
}

static int load_logo(const struct freeview_channel *channel, struct logo_pixels *out) {
  char path[PATH_TEXT];
  cache_path("logo", channel->logo_url, path, sizeof path);
  out->number = channel->lcn;
  int64_t saved_at = 0;
  const int cached = !read_stamped(path, &saved_at, out->pixels, LOGO_BYTES);
  if (cached && time(NULL) - saved_at < WEEK_SECONDS) return 0;
  struct picture source;
  if (!clock_set() || download_logo(channel->logo_url, &source)) return !cached;
  scale_logo(&source, out->pixels);
  picture_free(&source);
  write_stamped(path, time(NULL), out->pixels, LOGO_BYTES);
  return 0;
}

static int download_logo(const char *url, struct picture *out) {
  char in_alpine[PATH_TEXT];
  char on_host[PATH_TEXT];
  work_paths("logo.png", in_alpine, on_host);
  if (fetch(url, "logo.png", PNG_BYTES)) return 1;
  size_t size = 0;
  unsigned char *png = read_file(on_host, PNG_BYTES, &size);
  unlink(on_host);
  unsigned width = 0;
  unsigned height = 0;
  LodePNGState state;
  lodepng_state_init(&state);
  const int sane = png && !lodepng_inspect(&width, &height, &state, png, size) &&
    width <= PNG_SIDE_LIMIT && height <= PNG_SIDE_LIMIT;
  lodepng_state_cleanup(&state);
  unsigned char *rgba = NULL;
  const unsigned failed = sane ? lodepng_decode32(&rgba, &width, &height, png, size) : 1;
  free(png);
  const int converted = !failed && rgba && !picture_from_rgba(rgba, (int)width, (int)height, out);
  free(rgba);
  return !converted;
}

static void scale_logo(const struct picture *source, uint32_t *out) {
  picture_contain(source, out, GUIDE_WIDTH, GUIDE_HEIGHT);
  picture_contain(source, out + GUIDE_PIXELS, ROW_WIDTH, ROW_HEIGHT);
  picture_contain(source, out + GUIDE_PIXELS + ROW_PIXELS, SHEET_WIDTH, SHEET_HEIGHT);
}

static const struct freeview_listing *find_listing(const char *triplet, int64_t start,
  const char *title) {
  const int64_t window = start / WINDOW_SECONDS * WINDOW_SECONDS;
  const int64_t candidates[3] = {window, window - WINDOW_SECONDS, window + WINDOW_SECONDS};
  const int near[3] = {1, start - window <= FREEVIEW_MATCH_SECONDS,
    window + WINDOW_SECONDS - start <= FREEVIEW_MATCH_SECONDS};
  for (int i = 0; i < 3; i++) {
    if (!near[i]) continue;
    const struct listing_window *listings = window_listings(triplet, candidates[i]);
    if (!listings) continue;
    const struct freeview_listing *found = freeview_match(listings->listings, listings->count,
      start, title);
    if (found) return found;
  }
  return NULL;
}

static const struct listing_window *window_listings(const char *triplet, int64_t start) {
  struct listing_window *window = window_slot(triplet, start);
  const int fresh = !strcmp(window->triplet, triplet) && window->start == start &&
    time(NULL) - window->fetched < WINDOW_FRESH_SECONDS;
  if (fresh) return window;
  return fetch_window(window, triplet, start) ? NULL : window;
}

static struct listing_window *window_slot(const char *triplet, int64_t start) {
  struct listing_window *oldest = &windows[0];
  for (int i = 0; i < WINDOW_SLOTS; i++) {
    if (!strcmp(windows[i].triplet, triplet) && windows[i].start == start) return &windows[i];
    if (windows[i].fetched < oldest->fetched) oldest = &windows[i];
  }
  return oldest;
}

static int fetch_window(struct listing_window *window, const char *triplet, int64_t start) {
  if (!clock_set() || !valid_triplet(triplet)) return 1;
  char upper[FREEVIEW_TRIPLET_TEXT];
  for (size_t i = 0; i < sizeof upper; i++) {
    upper[i] = (char)(triplet[i] >= 'a' && triplet[i] <= 'f' ? triplet[i] - 32 : triplet[i]);
    if (!triplet[i]) break;
  }
  char from[32];
  char to[32];
  freeview_format_time(start, from, sizeof from);
  freeview_format_time(start + WINDOW_SECONDS, to, sizeof to);
  char url[URL_TEXT];
  snprintf(url, sizeof url, "%s/epgs/%s?start=%s&end=%s%s", FREEVIEW_API, upper, from, to,
    LISTING_QUERY);
  char in_alpine[PATH_TEXT];
  char on_host[PATH_TEXT];
  work_paths("listings.json", in_alpine, on_host);
  if (fetch(url, "listings.json", JSON_BYTES)) return 1;
  size_t size = 0;
  char *json = (char *)read_file(on_host, JSON_BYTES, &size);
  unlink(on_host);
  if (!json) return 1;
  window->count = freeview_parse_listings(json, window->listings, FREEVIEW_LISTING_LIMIT);
  free(json);
  snprintf(window->triplet, sizeof window->triplet, "%s", triplet);
  window->start = start;
  window->fetched = time(NULL);
  printf("FREETVBOXD IMAGERY LISTINGS=%d CHANNEL=%s\n", window->count, triplet);
  return 0;
}

static int load_picture(const char *url, int64_t stop, uint32_t *out) {
  char path[PATH_TEXT];
  cache_path("picture", url, path, sizeof path);
  int64_t aired_until = 0;
  if (!read_stamped(path, &aired_until, out, PICTURE_BYTES)) {
    if (stop > aired_until) raise_stamp(path, stop);
    return 0;
  }
  if (!clock_set() || download_picture(url, out)) return 1;
  write_stamped(path, stop, out, PICTURE_BYTES);
  prune_pictures();
  return 0;
}

static int download_picture(const char *url, uint32_t *out) {
  char in_alpine[PATH_TEXT];
  char on_host[PATH_TEXT];
  work_paths("picture.jpg", in_alpine, on_host);
  if (fetch(url, "picture.jpg", JPEG_BYTES)) return 1;
  const int failed = decode_jpeg(in_alpine, out);
  unlink(on_host);
  return failed;
}

static int decode_jpeg(const char *jpeg_path, uint32_t *out) {
  struct picture source;
  if (read_jpeg(jpeg_path, PICTURE_WIDTH, PICTURE_HEIGHT, &source)) return 1;
  picture_cover(&source, out, PICTURE_WIDTH, PICTURE_HEIGHT);
  picture_free(&source);
  return 0;
}

static int read_jpeg(const char *jpeg_path, int wanted_width, int wanted_height,
  struct picture *out) {
  char ppm_in_alpine[PATH_TEXT];
  char ppm_on_host[PATH_TEXT];
  char jpeg_on_host[PATH_TEXT];
  work_paths("picture.ppm", ppm_in_alpine, ppm_on_host);
  snprintf(jpeg_on_host, sizeof jpeg_on_host, "%s%s", ALPINE_ROOT, jpeg_path);
  size_t size = 0;
  unsigned char *jpeg = read_file(jpeg_on_host, JPEG_BYTES, &size);
  int width = 0;
  int height = 0;
  const int sized = jpeg && !picture_jpeg_size(jpeg, size, &width, &height);
  free(jpeg);
  if (!sized) return 1;
  char scale[16];
  snprintf(scale, sizeof scale, "1/%d",
    picture_jpeg_scale(width, height, wanted_width, wanted_height));
  const char *const arguments[] = {
    DJPEG_COMMAND, "-scale", scale, "-pnm", "-outfile", ppm_in_alpine, jpeg_path, NULL,
  };
  unlink(ppm_on_host);
  if (run_in_alpine(arguments)) {
    printf("FREETVBOXD IMAGERY DJPEG FAILED\n");
    unlink(ppm_on_host);
    return 1;
  }
  unsigned char *ppm = read_file(ppm_on_host, PPM_BYTES, &size);
  unlink(ppm_on_host);
  const int parsed = ppm && !picture_parse_ppm(ppm, size, out);
  free(ppm);
  return !parsed;
}

int imagery_decode_jpeg(const unsigned char *jpeg, size_t size, struct picture *out) {
  char jpeg_in_alpine[PATH_TEXT];
  char jpeg_on_host[PATH_TEXT];
  char ppm_in_alpine[PATH_TEXT];
  char ppm_on_host[PATH_TEXT];
  work_paths("game-art.jpg", jpeg_in_alpine, jpeg_on_host);
  work_paths("game-art.ppm", ppm_in_alpine, ppm_on_host);
  mkdir(WORK_ON_HOST, 0755);
  FILE *file = fopen(jpeg_on_host, "wb");
  if (!file) return 1;
  const int written = fwrite(jpeg, 1, size, file) == size;
  if (fclose(file) || !written) {
    unlink(jpeg_on_host);
    return 1;
  }
  const char *const arguments[] = {
    DJPEG_COMMAND, "-pnm", "-outfile", ppm_in_alpine, jpeg_in_alpine, NULL,
  };
  unlink(ppm_on_host);
  const int failed = run_in_alpine_for(arguments, GAME_ART_DECODE_SECONDS);
  unlink(jpeg_on_host);
  size_t ppm_size = 0;
  unsigned char *ppm = failed ? NULL : read_file(ppm_on_host, PPM_BYTES, &ppm_size);
  unlink(ppm_on_host);
  if (failed) printf("FREETVBOXD GAME_ART DJPEG FAILED\n");
  const int parsed = ppm && !picture_parse_ppm(ppm, ppm_size, out);
  free(ppm);
  return !parsed;
}

static void prune_pictures(void) {
  int count = 0;
  char oldest[PATH_TEXT];
  while (oldest_picture(oldest, sizeof oldest, &count) && count > PICTURE_CACHE_FILES) {
    unlink(oldest);
  }
}

static int oldest_picture(char *out, size_t size, int *count) {
  DIR *directory = opendir(IMAGERY_DIRECTORY);
  if (!directory) return 0;
  const int64_t expired_before = (int64_t)time(NULL) - PICTURE_KEEP_SECONDS;
  int64_t oldest_stop = 0;
  int found = 0;
  *count = 0;
  struct dirent *entry;
  while ((entry = readdir(directory))) {
    if (strncmp(entry->d_name, "picture-", 8)) continue;
    char path[PATH_TEXT];
    snprintf(path, sizeof path, "%s/%s", IMAGERY_DIRECTORY, entry->d_name);
    int64_t stop = 0;
    if (read_stamp(path, &stop) || (clock_set() && stop < expired_before)) {
      unlink(path);
      continue;
    }
    (*count)++;
    if (found && stop >= oldest_stop) continue;
    found = 1;
    oldest_stop = stop;
    snprintf(out, size, "%s", path);
  }
  closedir(directory);
  return found;
}

static int fetch(const char *url, const char *name, long limit) {
  char in_alpine[PATH_TEXT];
  char on_host[PATH_TEXT];
  work_paths(name, in_alpine, on_host);
  char most[24];
  snprintf(most, sizeof most, "%ld", limit);
  unlink(on_host);
  const char *const arguments[] = {
    CURL_COMMAND, "-sf", "--proto", "=https", "--max-time", FETCH_SECONDS, "--max-filesize", most,
    "-o", in_alpine, url, NULL,
  };
  const int failed = run_in_alpine(arguments);
  if (failed) {
    printf("FREETVBOXD IMAGERY FETCH FAILED %s\n", name);
    unlink(on_host);
  }
  return failed;
}

static int run_in_alpine(const char *const *arguments) {
  return run_in_alpine_for(arguments, 0);
}

static int run_in_alpine_for(const char *const *arguments, int limit_seconds) {
  char *argv[ARGUMENT_LIMIT + 3];
  int count = 0;
  argv[count++] = (char *)CHROOT_COMMAND;
  argv[count++] = (char *)ALPINE_ROOT;
  for (int i = 0; arguments[i] && count < ARGUMENT_LIMIT + 2; i++) {
    argv[count++] = (char *)arguments[i];
  }
  argv[count] = NULL;
  char *environment[] = {(char *)"PATH=/usr/bin:/bin:/usr/sbin:/sbin", (char *)"HOME=/root", NULL};
  const pid_t child = fork();
  if (child < 0) return 1;
  if (child == 0) run_limited_tool(argv, environment);
  int status = 0;
  if (wait_for_child(child, limit_seconds, &status)) return 1;
  return !WIFEXITED(status) || WEXITSTATUS(status) != 0;
}

static void run_limited_tool(char *const *argv, char *const *environment) {
  const int nothing = open("/dev/null", O_RDWR);
  if (nothing < 0) _exit(126);
  dup2(nothing, 0);
  dup2(nothing, 1);
  dup2(nothing, 2);
  if (nothing > 2) close(nothing);
  child_limits_expendable(CHILD_LIMITS_PICTURE_TOOL_BYTES);
  execve(CHROOT_COMMAND, argv, environment);
  _exit(127);
}

static int wait_for_child(pid_t child, int limit_seconds, int *status) {
  if (limit_seconds <= 0) return waitpid(child, status, 0) != child;
  const struct timespec pause = {0, CHILD_POLL_MS * 1000000L};
  for (int waited_ms = 0; waited_ms < limit_seconds * 1000; waited_ms += CHILD_POLL_MS) {
    const pid_t done = waitpid(child, status, WNOHANG);
    if (done == child) return 0;
    if (done < 0) return 1;
    nanosleep(&pause, NULL);
  }
  printf("FREETVBOXD IMAGERY CHILD TIMED OUT SECONDS=%d\n", limit_seconds);
  kill(child, SIGKILL);
  waitpid(child, status, 0);
  return 1;
}

static int clock_set(void) {
  return time(NULL) > CLOCK_SET_AFTER;
}

static int valid_triplet(const char *triplet) {
  if (!triplet[0]) return 0;
  for (const char *at = triplet; *at; at++) {
    const int hex = (*at >= '0' && *at <= '9') || (*at >= 'a' && *at <= 'f') ||
      (*at >= 'A' && *at <= 'F');
    if (!hex && *at != ':') return 0;
  }
  return 1;
}

static void cache_path(const char *kind, const char *url, char *out, size_t size) {
  logo_cache_path(IMAGERY_DIRECTORY, kind, url, out, size);
}

static void work_paths(const char *name, char *in_alpine, char *on_host) {
  snprintf(in_alpine, PATH_TEXT, "%s/%s", WORK_IN_ALPINE, name);
  snprintf(on_host, PATH_TEXT, "%s/%s", WORK_ON_HOST, name);
}

static unsigned char *read_file(const char *path, long limit, size_t *size) {
  FILE *file = fopen(path, "rb");
  if (!file) return NULL;
  unsigned char *data = malloc((size_t)limit + 1);
  *size = data ? fread(data, 1, (size_t)limit + 1, file) : 0;
  fclose(file);
  if (data && *size <= (size_t)limit) {
    data[*size] = 0;
    return data;
  }
  free(data);
  return NULL;
}

static int write_stamped(const char *path, int64_t stamp, const void *data, size_t size) {
  char temporary[PATH_TEXT + 8];
  snprintf(temporary, sizeof temporary, "%s.new", path);
  FILE *file = fopen(temporary, "wb");
  if (!file) return 1;
  const int written = fwrite(&stamp, sizeof stamp, 1, file) == 1 &&
    fwrite(data, 1, size, file) == size;
  if (fclose(file) || !written) {
    unlink(temporary);
    return 1;
  }
  return rename(temporary, path) != 0;
}

static int read_stamped(const char *path, int64_t *stamp, void *out, size_t size) {
  FILE *file = fopen(path, "rb");
  if (!file) return 1;
  const int read = fread(stamp, sizeof *stamp, 1, file) == 1 && fread(out, 1, size, file) == size;
  const int longer = fgetc(file) != EOF;
  fclose(file);
  return !read || longer;
}

static int read_stamp(const char *path, int64_t *stamp) {
  FILE *file = fopen(path, "rb");
  if (!file) return 1;
  const int read = fread(stamp, sizeof *stamp, 1, file) == 1;
  fclose(file);
  return !read;
}

static void raise_stamp(const char *path, int64_t stamp) {
  FILE *file = fopen(path, "r+b");
  if (!file) return;
  fwrite(&stamp, sizeof stamp, 1, file);
  fclose(file);
}
