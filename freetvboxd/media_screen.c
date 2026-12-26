#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "media_home.h"
#include "media_picture.h"
#include "media_places.h"
#include "media_progress.h"
#include "media_screen.h"
#include "media_session.h"
#include "monotonic.h"
#include "ui.h"
#include "ui_media_rules.h"

#define PLACES_POLL_MS 1000
#define SEARCH_START_MS 2500
#define SEARCH_AGAIN_MS 60000
#define NOTICE_MS 5000
#define DETAIL_LIMIT 32
#define THUMB_LIMIT 32
#define THUMB_SCALE 2
#define DEEP_LEVELS 5
#define DEEP_FOLDERS 300
#define DEEP_FILES 2000
#define LOOK_LEVELS 3
#define LOOK_FOLDERS 60

enum answer_kind {
  ANSWER_PLACES, ANSWER_NOTICE, ANSWER_LIST, ANSWER_DETAILS, ANSWER_PICTURE, ANSWER_OPENED,
};

struct list_job {
  int wanted;
  unsigned request;
  char place[MEDIA_PLACE_ID];
  char folder[MEDIA_PATH_LIMIT];
  enum media_order order;
  int deep;
};

struct detail_job {
  unsigned request;
  int index;
  char place[MEDIA_PLACE_ID];
  char path[MEDIA_PATH_LIMIT];
  char name[MEDIA_NAME_LIMIT];
  enum ui_media_kind kind;
  int64_t bytes;
};

struct picture_job {
  unsigned request;
  char place[MEDIA_PLACE_ID];
  char path[MEDIA_PATH_LIMIT];
  int width;
  int height;
  int cover;
};

struct play_job {
  int wanted;
  unsigned number;
  struct ui_media_play play;
};

struct places_answer {
  struct ui_media_place places[UI_MEDIA_PLACE_LIMIT];
  int count;
  int scanning;
};

struct details_answer {
  int index;
  int children;
  int seconds;
  int position_seconds;
  char refusal[MEDIA_REFUSAL_TEXT];
  char title[MEDIA_TITLE_LIMIT];
  char artist[MEDIA_TITLE_LIMIT];
  char album[MEDIA_TITLE_LIMIT];
};

struct opened_answer {
  enum media_answer answer;
  unsigned session;
  int from_seconds;
  struct media_facts facts;
};

struct answer {
  struct answer *next;
  enum answer_kind kind;
  unsigned request;
  union {
    struct places_answer places;
    enum ui_stick_notice notice;
    struct details_answer details;
    struct ui_media_picture picture;
    struct opened_answer opened;
    struct {
      enum media_answer answer;
      struct media_listing listing;
    } list;
  } is;
};

struct walk {
  const struct list_job *job;
  struct media_listing found;
  int room;
  int folders;
};

static struct media_screen_hooks hooks;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t work = PTHREAD_COND_INITIALIZER;
static struct list_job wanted_list;
static struct detail_job details[DETAIL_LIMIT];
static int detail_count;
static struct picture_job thumbs[THUMB_LIMIT];
static int thumb_count;
static struct picture_job wanted_photo;
static struct play_job wanted_play;
static struct answer *first_answer;
static struct answer **last_answer = &first_answer;
static unsigned newest_play;
static int64_t searched_at_ms;
static int search_wanted;
static unsigned playing_request;
static int playing_home;
static int checking_home;
static int64_t search_asked_ms;
static char playing_place[MEDIA_PLACE_ID];
static int shown_position;
static int shown_length;
static unsigned samples_seen;

static void start_thread(void *(*run)(void *));
static void ask_open(void);
static void ask_scan(void);
static void ask_list(unsigned request, const char *place, const char *folder,
  enum ui_media_order order, int folders_too);
static void ask_details(unsigned request, int index, const char *place, const char *path,
  enum ui_media_kind kind, const char *name, int64_t bytes);
static void ask_picture(unsigned request, const char *place, const char *path, int width,
  int height, int cover);
static void forget_pictures(void);
static void ask_play(const struct ui_media_play *play);
static void forget_place(const char *place);
static void *watch_places(void *argument);
static int read_places(struct places_answer *out);
static void hold_new_sticks(struct places_answer *places, const struct ui_stick_watch *watch);
static void tell_stick(const struct ui_media_place *place);
static int holds_media(const char *place, const char *folder, int levels, int *folders,
  int *has_games);
static void *read_lists(void *argument);
static enum media_answer read_deep(const struct list_job *job, struct media_listing *out);
static enum media_answer walk_folder(struct walk *walk, const char *folder, const char *below,
  int levels);
static int take_file(struct walk *walk, struct media_entry *entry, const char *below);
static int superseded(const struct list_job *job);
static void *read_details(void *argument);
static void describe(const struct detail_job *job, struct details_answer *out);
static void describe_track(const struct detail_job *job, struct details_answer *out);
static void *read_pictures(void *argument);
static void fill_picture(const struct picture_job *job, struct ui_media_picture *out);
static void *open_files(void *argument);
static struct answer *new_answer(enum answer_kind kind, unsigned request);
static void post(struct answer *answer);
static struct answer *take_answer(void);
static void apply_answer(struct answer *answer);
static void drop_answer(struct answer *answer);
static void apply_list(unsigned request, enum media_answer result,
  const struct media_listing *listing);
static void apply_details(unsigned request, const struct details_answer *found);
static void apply_opened(unsigned number, const struct opened_answer *opened);
static int start_opened(const struct opened_answer *opened);
static void finish(enum ui_media_end end, const char *refusal);
static void end_early(void);
static int place_present(const char *place);
static char *file_title(const struct media_entry *entry, int names_are_paths);
static void copy(char *out, size_t size, const char *text);

void media_screen_start(const struct media_screen_hooks *wanted) {
  hooks = *wanted;
  const struct ui_media_handlers handlers = {
    .open = ask_open, .scan = ask_scan, .list = ask_list, .details = ask_details,
    .picture = ask_picture, .forget_pictures = forget_pictures, .play = ask_play,
    .forget_place = forget_place, .save_slideshow = hooks.save_slideshow,
  };
  ui_set_media_handlers(&handlers);
  start_thread(watch_places);
  start_thread(read_lists);
  start_thread(read_details);
  start_thread(read_pictures);
  start_thread(open_files);
}

void media_screen_apply(void) {
  struct answer *answer;
  while ((answer = take_answer())) {
    apply_answer(answer);
    free(answer);
  }
  const int waiting = monotonic_ms() - search_asked_ms < SEARCH_START_MS;
  if (!checking_home || waiting || media_home_searching()) return;
  checking_home = 0;
  end_early();
}

int media_screen_follow(const struct player_view *view) {
  if (!playing_request || view->request != playing_request) return 0;
  const int measured = view->position_request == playing_request &&
    view->position_samples != samples_seen;
  if (measured) {
    samples_seen = view->position_samples;
    const int position = (int)(view->position_ms / 1000);
    const int length = (int)(view->total_ms / 1000);
    if (position != shown_position || length != shown_length) {
      shown_position = position;
      shown_length = length;
      ui_media_set_progress(position, length);
    }
  }
  if (checking_home) return 1;
  if (view->ended_request == playing_request && view->state == UI_PLAYER_IDLE) {
    finish(UI_MEDIA_END_FINISHED, "");
    return 1;
  }
  if (view->state != UI_PLAYER_FAILED) return 0;
  if (playing_home) {
    checking_home = 1;
    ask_scan();
    search_asked_ms = monotonic_ms();
    return 1;
  }
  end_early();
  return 1;
}

void media_screen_stop(void) {
  pthread_mutex_lock(&lock);
  wanted_play.wanted = 0;
  newest_play++;
  pthread_mutex_unlock(&lock);
  playing_request = 0;
  checking_home = 0;
  player_expect_media(0);
}

static void start_thread(void *(*run)(void *)) {
  pthread_t thread;
  if (pthread_create(&thread, NULL, run, NULL)) printf("FREETVBOXD MEDIA SCREEN THREAD FAILED\n");
  else pthread_detach(thread);
}

static void ask_open(void) {
  pthread_mutex_lock(&lock);
  if (!searched_at_ms || monotonic_ms() - searched_at_ms > SEARCH_AGAIN_MS) search_wanted = 1;
  pthread_cond_broadcast(&work);
  pthread_mutex_unlock(&lock);
}

static void ask_scan(void) {
  pthread_mutex_lock(&lock);
  search_wanted = 1;
  pthread_cond_broadcast(&work);
  pthread_mutex_unlock(&lock);
}

static void ask_list(unsigned request, const char *place, const char *folder,
  enum ui_media_order order, int folders_too) {
  pthread_mutex_lock(&lock);
  detail_count = 0;
  wanted_list = (struct list_job){.wanted = 1, .request = request,
    .order = (enum media_order)order, .deep = folders_too};
  copy(wanted_list.place, sizeof wanted_list.place, place);
  copy(wanted_list.folder, sizeof wanted_list.folder, folder);
  pthread_cond_broadcast(&work);
  pthread_mutex_unlock(&lock);
}

static void ask_details(unsigned request, int index, const char *place, const char *path,
  enum ui_media_kind kind, const char *name, int64_t bytes) {
  pthread_mutex_lock(&lock);
  if (detail_count == DETAIL_LIMIT) {
    memmove(details, details + 1, sizeof details[0] * (DETAIL_LIMIT - 1));
    detail_count--;
  }
  struct detail_job *job = &details[detail_count++];
  *job = (struct detail_job){.request = request, .index = index, .kind = kind, .bytes = bytes};
  copy(job->place, sizeof job->place, place);
  copy(job->path, sizeof job->path, path);
  copy(job->name, sizeof job->name, name);
  pthread_cond_broadcast(&work);
  pthread_mutex_unlock(&lock);
}

static void ask_picture(unsigned request, const char *place, const char *path, int width,
  int height, int cover) {
  struct picture_job job = {.request = request, .width = width, .height = height, .cover = cover};
  copy(job.place, sizeof job.place, place);
  copy(job.path, sizeof job.path, path);
  pthread_mutex_lock(&lock);
  if (!cover) {
    wanted_photo = job;
  } else {
    if (thumb_count == THUMB_LIMIT) {
      memmove(thumbs, thumbs + 1, sizeof thumbs[0] * (THUMB_LIMIT - 1));
      thumb_count--;
    }
    thumbs[thumb_count++] = job;
  }
  pthread_cond_broadcast(&work);
  pthread_mutex_unlock(&lock);
}

static void forget_pictures(void) {
  pthread_mutex_lock(&lock);
  thumb_count = 0;
  pthread_mutex_unlock(&lock);
}

static void ask_play(const struct ui_media_play *play) {
  if (playing_request) hooks.playing(player_stop());
  media_screen_stop();
  player_expect_media(1);
  pthread_mutex_lock(&lock);
  wanted_play = (struct play_job){1, newest_play, *play};
  pthread_cond_broadcast(&work);
  pthread_mutex_unlock(&lock);
}

static void forget_place(const char *place) {
  media_home_forget(place);
}

static void *watch_places(void *argument) {
  (void)argument;
  static struct ui_stick_watch watch;
  static struct places_answer told;
  int told_once = 0;
  for (;;) {
    pthread_mutex_lock(&lock);
    const int search = search_wanted;
    search_wanted = 0;
    if (search) searched_at_ms = monotonic_ms();
    pthread_mutex_unlock(&lock);
    if (search) {
      char address[MEDIA_HOST_LIMIT];
      hooks.own_address(address, sizeof address);
      media_home_leave_out(address);
      media_home_search();
    }
    struct places_answer now;
    memset(&now, 0, sizeof now);
    read_places(&now);
    const int ready = ui_stick_watch_step(&watch, now.places, now.count, monotonic_ms());
    if (ready >= 0 && !hooks.no_notices()) tell_stick(&now.places[ready]);
    hold_new_sticks(&now, &watch);
    if (!told_once || memcmp(&now, &told, sizeof now)) {
      struct answer *answer = new_answer(ANSWER_PLACES, 0);
      if (answer) {
        answer->is.places = now;
        post(answer);
        told = now;
        told_once = 1;
      }
    }
    usleep(PLACES_POLL_MS * 1000);
  }
  return NULL;
}

static int read_places(struct places_answer *out) {
  struct media_place found[MEDIA_PLACE_LIMIT];
  const struct media_place_sources sources = media_places_of_box();
  const int count = media_places_read(&sources, found, MEDIA_PLACE_LIMIT);
  out->scanning = media_home_searching();
  for (int i = 0; i < count && out->count < UI_MEDIA_PLACE_LIMIT; i++) {
    struct ui_media_place *place = &out->places[out->count++];
    copy(place->id, sizeof place->id, found[i].id);
    copy(place->name, sizeof place->name, found[i].name);
    copy(place->maker, sizeof place->maker, found[i].maker);
    place->bytes = found[i].bytes;
    place->home = found[i].kind == MEDIA_PLACE_HOME;
    place->readable = found[i].readable;
  }
  return out->count;
}

static void hold_new_sticks(struct places_answer *places, const struct ui_stick_watch *watch) {
  const int64_t now = monotonic_ms();
  const int found = places->count;
  places->count = 0;
  for (int i = 0; i < found; i++) {
    if (!ui_stick_settled(watch, &places->places[i], now)) continue;
    places->places[places->count++] = places->places[i];
  }
  memset(&places->places[places->count], 0,
    sizeof places->places[0] * (size_t)(UI_MEDIA_PLACE_LIMIT - places->count));
}

static void tell_stick(const struct ui_media_place *place) {
  int folders = 0;
  int has_games = 0;
  const int has_media = place->readable &&
    holds_media(place->id, "", LOOK_LEVELS, &folders, &has_games);
  struct answer *answer = new_answer(ANSWER_NOTICE, 0);
  if (!answer) return;
  answer->is.notice = ui_stick_notice_of(place->readable, has_media, has_games);
  printf("FREETVBOXD MEDIA STICK READABLE=%d MEDIA=%d GAMES=%d FOLDERS=%d\n", place->readable,
    has_media, has_games, folders);
  post(answer);
}

static int holds_media(const char *place, const char *folder, int levels, int *folders,
  int *has_games) {
  const struct media_place_sources sources = media_places_of_box();
  struct media_listing listing;
  if (++*folders > LOOK_FOLDERS) return 0;
  if (media_place_list(&sources, place, folder, MEDIA_BY_NAME, &listing) != MEDIA_OK) return 0;
  if (listing.has_games) *has_games = 1;
  int found = 0;
  for (int i = 0; i < listing.count && !found; i++) found = listing.entries[i].kind != MEDIA_FOLDER;
  for (int i = 0; i < listing.count && !found && levels > 1; i++) {
    char below[MEDIA_PATH_LIMIT];
    const int length = snprintf(below, sizeof below, "%s%s%s", folder, folder[0] ? "/" : "",
      listing.entries[i].name);
    if (length < (int)sizeof below) {
      found = holds_media(place, below, levels - 1, folders, has_games);
    }
  }
  media_listing_free(&listing);
  return found;
}

static void *read_lists(void *argument) {
  (void)argument;
  for (;;) {
    pthread_mutex_lock(&lock);
    while (!wanted_list.wanted) pthread_cond_wait(&work, &lock);
    const struct list_job job = wanted_list;
    wanted_list.wanted = 0;
    pthread_mutex_unlock(&lock);
    struct answer *answer = new_answer(ANSWER_LIST, job.request);
    if (!answer) continue;
    const struct media_place_sources sources = media_places_of_box();
    answer->is.list.answer = job.deep ? read_deep(&job, &answer->is.list.listing)
      : media_place_list(&sources, job.place, job.folder, job.order, &answer->is.list.listing);
    post(answer);
  }
  return NULL;
}

static enum media_answer read_deep(const struct list_job *job, struct media_listing *out) {
  struct walk walk = {.job = job};
  const enum media_answer answer = walk_folder(&walk, job->folder, "", DEEP_LEVELS);
  if (answer != MEDIA_OK && !walk.found.count) {
    media_listing_free(&walk.found);
    return answer;
  }
  *out = walk.found;
  return MEDIA_OK;
}

static enum media_answer walk_folder(struct walk *walk, const char *folder, const char *below,
  int levels) {
  const struct media_place_sources sources = media_places_of_box();
  struct media_listing listing;
  if (++walk->folders > DEEP_FOLDERS || superseded(walk->job)) return MEDIA_OK;
  enum media_answer answer = media_place_list(&sources, walk->job->place, folder, walk->job->order,
    &listing);
  if (answer != MEDIA_OK) return answer;
  walk->found.names_are_paths = listing.names_are_paths;
  for (int i = 0; i < listing.count && answer == MEDIA_OK; i++) {
    if (listing.entries[i].kind == MEDIA_FOLDER) continue;
    if (take_file(walk, &listing.entries[i], below)) answer = MEDIA_NO_MEMORY;
  }
  for (int i = 0; i < listing.count && answer == MEDIA_OK && levels > 1; i++) {
    const struct media_entry *entry = &listing.entries[i];
    if (entry->kind != MEDIA_FOLDER || walk->found.count >= DEEP_FILES) continue;
    char path[MEDIA_PATH_LIMIT];
    char inside[MEDIA_PATH_LIMIT];
    const int whole = snprintf(path, sizeof path, "%s%s%s",
      listing.names_are_paths ? "" : folder, listing.names_are_paths || !folder[0] ? "" : "/",
      entry->name) < (int)sizeof path;
    snprintf(inside, sizeof inside, "%s%s/", below, entry->name);
    if (whole) walk_folder(walk, path, listing.names_are_paths ? "" : inside, levels - 1);
  }
  media_listing_free(&listing);
  return answer;
}

static int take_file(struct walk *walk, struct media_entry *entry, const char *below) {
  if (walk->found.count >= DEEP_FILES) return 0;
  if (walk->found.count == walk->room) {
    const int room = walk->room ? walk->room * 2 : 64;
    struct media_entry *grown = realloc(walk->found.entries, sizeof *grown * (size_t)room);
    if (!grown) return -1;
    walk->found.entries = grown;
    walk->room = room;
  }
  struct media_entry *taken = &walk->found.entries[walk->found.count];
  *taken = *entry;
  if (below[0]) {
    const size_t size = strlen(below) + strlen(entry->name) + 1;
    taken->name = malloc(size);
    if (!taken->name) return -1;
    snprintf(taken->name, size, "%s%s", below, entry->name);
    free(entry->name);
  }
  entry->name = entry->title = entry->artist = entry->album = NULL;
  walk->found.count++;
  return 0;
}

static int superseded(const struct list_job *job) {
  pthread_mutex_lock(&lock);
  const int newer = wanted_list.wanted && wanted_list.request != job->request;
  pthread_mutex_unlock(&lock);
  return newer;
}

static void *read_details(void *argument) {
  (void)argument;
  for (;;) {
    pthread_mutex_lock(&lock);
    while (!detail_count || wanted_play.wanted) pthread_cond_wait(&work, &lock);
    const struct detail_job job = details[0];
    memmove(details, details + 1, sizeof details[0] * (size_t)(detail_count - 1));
    detail_count--;
    pthread_mutex_unlock(&lock);
    struct answer *answer = new_answer(ANSWER_DETAILS, job.request);
    if (!answer) continue;
    describe(&job, &answer->is.details);
    post(answer);
  }
  return NULL;
}

static void describe(const struct detail_job *job, struct details_answer *out) {
  out->index = job->index;
  out->children = UI_MEDIA_UNKNOWN;
  if (job->kind == UI_MEDIA_KIND_FOLDER) {
    const struct media_place_sources sources = media_places_of_box();
    struct media_listing listing;
    if (media_place_list(&sources, job->place, job->path, MEDIA_BY_NAME, &listing) != MEDIA_OK) {
      return;
    }
    out->children = listing.count;
    media_listing_free(&listing);
    return;
  }
  struct media_progress progress;
  if (media_progress_find(job->bytes, job->name, &progress)) {
    copy(out->refusal, sizeof out->refusal, progress.refusal);
    out->seconds = progress.length_seconds;
    out->position_seconds = progress.finished ? 0 : progress.position_seconds;
  }
  if (job->kind == UI_MEDIA_KIND_MUSIC && !out->refusal[0]) describe_track(job, out);
}

static void describe_track(const struct detail_job *job, struct details_answer *out) {
  struct media_facts *facts = malloc(sizeof *facts);
  int64_t bytes = 0;
  if (facts && media_session_facts(job->place, job->path, facts, &bytes) == MEDIA_OK) {
    out->seconds = (int)(facts->length_ms / 1000);
    if (!facts->plays) copy(out->refusal, sizeof out->refusal, facts->refusal);
    copy(out->title, sizeof out->title, facts->title);
    copy(out->artist, sizeof out->artist, facts->artist);
    copy(out->album, sizeof out->album, facts->album);
  }
  free(facts);
}

static void *read_pictures(void *argument) {
  (void)argument;
  for (;;) {
    pthread_mutex_lock(&lock);
    while (!wanted_photo.request && !thumb_count) pthread_cond_wait(&work, &lock);
    struct picture_job job = wanted_photo;
    if (job.request) {
      wanted_photo.request = 0;
    } else {
      job = thumbs[0];
      memmove(thumbs, thumbs + 1, sizeof thumbs[0] * (size_t)(thumb_count - 1));
      thumb_count--;
    }
    pthread_mutex_unlock(&lock);
    struct answer *answer = new_answer(ANSWER_PICTURE, job.request);
    if (!answer) continue;
    fill_picture(&job, &answer->is.picture);
    post(answer);
  }
  return NULL;
}

static void fill_picture(const struct picture_job *job, struct ui_media_picture *out) {
  struct picture picture = {0};
  const int scale = job->cover ? THUMB_SCALE : 1;
  out->request = job->request;
  if (media_picture_read(job->place, job->path, job->width * scale, job->height * scale,
    &picture) != MEDIA_OK) return;
  if (!job->cover) {
    out->width = picture.width;
    out->height = picture.height;
    out->pixels = picture.pixels;
    return;
  }
  out->pixels = malloc((size_t)job->width * (size_t)job->height * sizeof *out->pixels);
  if (out->pixels) {
    out->width = job->width;
    out->height = job->height;
    picture_cover(&picture, out->pixels, job->width, job->height);
  }
  picture_free(&picture);
}

static void *open_files(void *argument) {
  (void)argument;
  for (;;) {
    pthread_mutex_lock(&lock);
    while (!wanted_play.wanted) pthread_cond_wait(&work, &lock);
    const struct play_job job = wanted_play;
    pthread_mutex_unlock(&lock);
    struct answer *answer = new_answer(ANSWER_OPENED, job.number);
    if (answer) {
      struct opened_answer *opened = &answer->is.opened;
      opened->from_seconds = job.play.from_seconds;
      opened->answer = media_session_open(job.play.place, job.play.path, job.play.video_allowed,
        &opened->session, &opened->facts);
    }
    pthread_mutex_lock(&lock);
    if (wanted_play.number == job.number) wanted_play.wanted = 0;
    pthread_cond_broadcast(&work);
    pthread_mutex_unlock(&lock);
    if (answer) post(answer);
  }
  return NULL;
}

static struct answer *new_answer(enum answer_kind kind, unsigned request) {
  struct answer *answer = calloc(1, sizeof *answer);
  if (!answer) return NULL;
  answer->kind = kind;
  answer->request = request;
  return answer;
}

static void post(struct answer *answer) {
  pthread_mutex_lock(&lock);
  *last_answer = answer;
  last_answer = &answer->next;
  pthread_mutex_unlock(&lock);
}

static struct answer *take_answer(void) {
  pthread_mutex_lock(&lock);
  struct answer *answer = first_answer;
  if (answer) first_answer = answer->next;
  if (!first_answer) last_answer = &first_answer;
  pthread_mutex_unlock(&lock);
  return answer;
}

static void apply_answer(struct answer *answer) {
  if (answer->kind == ANSWER_PLACES) {
    const struct places_answer *places = &answer->is.places;
    ui_media_set_places(places->places, places->count, places->scanning);
  }
  if (answer->kind == ANSWER_NOTICE) {
    ui_show_message_for(ui_stick_notice_text(answer->is.notice), NOTICE_MS);
  }
  if (answer->kind == ANSWER_LIST) {
    apply_list(answer->request, answer->is.list.answer, &answer->is.list.listing);
  }
  if (answer->kind == ANSWER_DETAILS) apply_details(answer->request, &answer->is.details);
  if (answer->kind == ANSWER_PICTURE) ui_media_set_picture(&answer->is.picture);
  if (answer->kind == ANSWER_OPENED) apply_opened(answer->request, &answer->is.opened);
  drop_answer(answer);
}

static void drop_answer(struct answer *answer) {
  if (answer->kind == ANSWER_LIST) media_listing_free(&answer->is.list.listing);
}

static void apply_list(unsigned request, enum media_answer result,
  const struct media_listing *listing) {
  struct ui_media_list list = {.answer = result == MEDIA_OK ? UI_MEDIA_ANSWER_OK
    : result == MEDIA_GONE ? UI_MEDIA_ANSWER_PLACE_GONE : UI_MEDIA_ANSWER_FAILED,
    .has_games = listing->has_games, .names_are_paths = listing->names_are_paths};
  struct ui_media_item *items = calloc((size_t)listing->count + 1, sizeof *items);
  if (!items) {
    list.answer = UI_MEDIA_ANSWER_FAILED;
    ui_media_set_list(request, &list);
    return;
  }
  for (int i = 0; i < listing->count; i++) {
    const struct media_entry *entry = &listing->entries[i];
    items[i] = (struct ui_media_item){
      .name = entry->name, .title = file_title(entry, listing->names_are_paths),
      .artist = entry->artist, .album = entry->album, .kind = (enum ui_media_kind)entry->kind,
      .children = entry->children, .seconds = entry->seconds, .bytes = entry->bytes,
      .modified = entry->modified,
    };
  }
  list.items = items;
  list.count = listing->count;
  ui_media_set_list(request, &list);
  for (int i = 0; i < listing->count; i++) free((char *)items[i].title);
  free(items);
}

static void apply_details(unsigned request, const struct details_answer *found) {
  const struct ui_media_details told = {.children = found->children, .seconds = found->seconds,
    .position_seconds = found->position_seconds, .title = found->title, .artist = found->artist,
    .album = found->album, .refusal = found->refusal};
  ui_media_set_details(request, found->index, &told);
}

static void apply_opened(unsigned number, const struct opened_answer *opened) {
  if (number != newest_play) {
    if (opened->session) media_session_close(opened->session);
    return;
  }
  if (!start_opened(opened) && number == newest_play) player_expect_media(0);
}

static int start_opened(const struct opened_answer *opened) {
  if (opened->answer == MEDIA_LOCKED) {
    ui_media_ended(UI_MEDIA_END_LOCKED, "");
    return 0;
  }
  if (opened->answer == MEDIA_GONE) {
    ui_media_ended(UI_MEDIA_END_PLACE_GONE, "");
    return 0;
  }
  if (opened->answer != MEDIA_OK || !opened->facts.plays) {
    ui_media_ended(UI_MEDIA_END_REFUSED,
      opened->answer == MEDIA_OK ? opened->facts.refusal : "unreadable");
    return 0;
  }
  if (hooks.refused()) {
    media_session_close(opened->session);
    return 0;
  }
  struct media_session_view view;
  if (media_session_read(opened->session, &view)) return 0;
  copy(playing_place, sizeof playing_place, view.place);
  playing_home = media_place_is_home(playing_place);
  shown_position = -1;
  shown_length = -1;
  samples_seen = 0;
  playing_request = player_play_media(opened->session, (unsigned)opened->from_seconds * 1000);
  hooks.playing(playing_request);
  const struct media_facts *facts = &opened->facts;
  const struct ui_media_facts told = {.title = facts->title, .artist = facts->artist,
    .album = facts->album, .kind = (enum ui_media_kind)facts->kind, .seconds = (int)(facts->length_ms / 1000),
    .sound_refused = facts->kind == MEDIA_VIDEO && facts->audio_count > 0 && facts->first_audio < 0};
  ui_media_set_facts(&told);
  return 1;
}

static void finish(enum ui_media_end end, const char *refusal) {
  playing_request = 0;
  ui_media_ended(end, refusal);
}

static void end_early(void) {
  if (!playing_request) return;
  if (place_present(playing_place)) finish(UI_MEDIA_END_REFUSED, "unreadable");
  else finish(UI_MEDIA_END_PLACE_GONE, "");
}

static int place_present(const char *place) {
  const struct media_place_sources sources = media_places_of_box();
  return media_place_present(&sources, place);
}

static char *file_title(const struct media_entry *entry, int names_are_paths) {
  char name[MEDIA_NAME_LIMIT];
  char shown[MEDIA_SHOWN_NAME_LIMIT];
  const char *slash = names_are_paths ? NULL : strrchr(entry->name, '/');
  const char *source = entry->title && entry->title[0] ? entry->title
    : slash ? slash + 1 : entry->name;
  copy(name, sizeof name, source);
  char *dot = names_are_paths || entry->kind == MEDIA_FOLDER ? NULL : strrchr(name, '.');
  if (dot && dot != name) *dot = 0;
  media_shown_name(name, shown, sizeof shown);
  return strdup(shown);
}

static void copy(char *out, size_t size, const char *text) {
  snprintf(out, size, "%s", text ? text : "");
}
