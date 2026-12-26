#include "../live_watch.c"

#define STREAM_LIMIT 8
#define PEER "192.168.1.9"
#define OTHER_PEER "192.168.1.8"

struct stream {
  int subscription;
  int connection;
  const char *peer;
  const char *channel;
  const char *user;
  const char *type;
};

static struct stream streams[STREAM_LIMIT];
static int stream_count;
static int deaf;
static int crossed;
static int subscription_reads;
static int change_at_read;
static int64_t clock_ms;
static int failures;

static void test_only_the_blocked_stream_stops(void);
static void test_a_reused_connection(void);
static void test_two_blocked_streams(void);
static void test_a_file_with_no_subscription(void);
static void test_a_change_between_reads(void);
static void test_a_stream_that_does_not_stop(void);
static void test_starts_in_another_order(void);
static void test_more_streams_than_the_box_remembers(void);
static void test_satip_stops_the_device(void);
static void reset(void);
static void play(int subscription, int connection, const char *peer, const char *channel);
static int plays(int connection);
static void drop(int index);
static int blocked(const char *uuid);
static int always(void);
static void expect(int condition, const char *test, const char *what);

int main(void) {
  hooks = (struct live_watch_hooks){always, blocked};
  test_only_the_blocked_stream_stops();
  test_a_reused_connection();
  test_two_blocked_streams();
  test_a_file_with_no_subscription();
  test_a_change_between_reads();
  test_a_stream_that_does_not_stop();
  test_starts_in_another_order();
  test_more_streams_than_the_box_remembers();
  test_satip_stops_the_device();
  if (failures) return 1;
  printf("live_watch_stop_test: all passed\n");
  return 0;
}

static void test_only_the_blocked_stream_stops(void) {
  const char *test = "one stream";
  for (int blocked_at = 0; blocked_at < 3; blocked_at++) {
    reset();
    for (int i = 0; i < 3; i++) {
      play(101 + i, 11 + i, PEER, i == blocked_at ? "Blocked" : "Open");
      play(201 + i, 21 + i, OTHER_PEER, "Open");
    }
    expect(check_streams(), test, "a stop is reported");
    for (int i = 0; i < 3; i++) {
      expect(plays(11 + i) == (i != blocked_at), test, "only the blocked channel stops");
      expect(plays(21 + i), test, "another device plays on");
    }
    expect(!check_streams(), test, "nothing is left to stop");
  }
}

static void test_a_reused_connection(void) {
  const char *test = "reused connection";
  reset();
  play(101, 15, PEER, "Open");
  play(102, 11, PEER, "Blocked");
  play(103, 13, PEER, "Open");
  check_streams();
  expect(!plays(11) && plays(15) && plays(13), test, "the order of the starts counts");
}

static void test_two_blocked_streams(void) {
  const char *test = "two blocked";
  reset();
  play(101, 11, PEER, "Blocked");
  play(102, 12, PEER, "Open");
  play(103, 13, PEER, "Blocked");
  check_streams();
  expect(!plays(11) && !plays(13) && plays(12), test, "both stop in one check");
}

static void test_a_file_with_no_subscription(void) {
  const char *test = "extra connection";
  reset();
  play(101, 11, PEER, "Blocked");
  play(0, 12, PEER, "");
  play(103, 13, PEER, "Open");
  check_streams();
  expect(!plays(11), test, "the blocked channel stops when the pair is not certain");
}

static void test_a_change_between_reads(void) {
  const char *test = "change between reads";
  reset();
  play(101, 11, PEER, "Open");
  play(102, 12, PEER, "Blocked");
  play(103, 13, PEER, "Open");
  change_at_read = 2;
  check_streams();
  expect(!plays(12), test, "the blocked channel stops");
  expect(plays(13) && plays(14), test, "the lists are read again and the others play on");
}

static void test_a_stream_that_does_not_stop(void) {
  const char *test = "no answer to the stop";
  reset();
  play(101, 11, PEER, "Blocked");
  play(102, 12, PEER, "Open");
  deaf = 11;
  check_streams();
  clock_ms += 2000;
  check_streams();
  expect(plays(12), test, "a slow stop leaves the other stream");
  clock_ms += CANCEL_WAIT_MS;
  check_streams();
  expect(!plays(12), test, "after 5 seconds every stream of the device is stopped");
}

static void test_starts_in_another_order(void) {
  const char *test = "crossed starts";
  reset();
  play(101, 11, PEER, "Open");
  play(102, 12, PEER, "Blocked");
  crossed = 1;
  check_streams();
  expect(plays(12) && !plays(11), test, "the first stop takes the wrong stream");
  crossed = 0;
  clock_ms += RETURN_CHECK_SECONDS * 1000;
  check_streams();
  expect(!plays(12), test, "the next check stops the blocked channel");
}

static void test_more_streams_than_the_box_remembers(void) {
  const char *test = "many stops";
  reset();
  play(101, 11, PEER, "Blocked");
  deaf = 11;
  check_streams();
  for (int i = 0; i < CANCELLED_LIMIT; i++) {
    play(201 + i, 21 + i, OTHER_PEER, "Blocked");
    check_streams();
    expect(!plays(21 + i), test, "each blocked stream stops");
  }
  deaf = 0;
  clock_ms += CANCEL_WAIT_MS;
  check_streams();
  expect(!plays(11), test, "a stream that was forgotten stops too");
}

static void test_satip_stops_the_device(void) {
  const char *test = "SAT>IP";
  reset();
  play(101, 11, PEER, "");
  streams[0].type = "SAT>IP";
  check_streams();
  expect(!plays(11), test, "an unknown SAT>IP stream stops");
}

static void reset(void) {
  memset(cancelled, 0, sizeof cancelled);
  stream_count = 0;
  deaf = 0;
  crossed = 0;
  subscription_reads = 0;
  change_at_read = 0;
  clock_ms = 1000;
}

static void play(int subscription, int connection, const char *peer, const char *channel) {
  streams[stream_count++] = (struct stream){subscription, connection, peer, channel, NULL, "HTTP"};
}

static int plays(int connection) {
  for (int i = 0; i < stream_count; i++) if (streams[i].connection == connection) return 1;
  return 0;
}

static void drop(int index) {
  memmove(&streams[index], &streams[index + 1],
    sizeof streams[0] * (size_t)(--stream_count - index));
}

static int blocked(const char *uuid) {
  return !strcmp(uuid, "blocked");
}

static int always(void) {
  return 1;
}

cJSON *tvh_get_json(const char *path) {
  const int connections = !strcmp(path, CONNECTIONS);
  if (!connections && ++subscription_reads == change_at_read + 1 && change_at_read) {
    drop(0);
    play(104, 14, PEER, "Open");
  }
  cJSON *root = cJSON_CreateObject();
  cJSON *entries = cJSON_AddArrayToObject(root, "entries");
  for (int i = 0; i < stream_count; i++) {
    const struct stream *stream = &streams[connections && !crossed ? stream_count - 1 - i : i];
    if (!connections && !stream->subscription) continue;
    cJSON *entry = cJSON_CreateObject();
    cJSON_AddNumberToObject(entry, "id", connections ? stream->connection : stream->subscription);
    cJSON_AddStringToObject(entry, connections ? "peer" : "hostname", stream->peer);
    cJSON_AddStringToObject(entry, connections ? "type" : "title", stream->type);
    if (!connections) cJSON_AddStringToObject(entry, "channel", stream->channel);
    if (!connections) cJSON_AddItemToObject(entry, "pids", cJSON_Parse("[0,900,901]"));
    cJSON_AddItemToArray(entries, entry);
  }
  return root;
}

int tvh_post_form(const char *path, const char *form) {
  expect(!strcmp(path, CANCEL), "cancel", "the path");
  const int id = atoi(form + strlen("id="));
  for (int i = 0; i < stream_count; i++) {
    if (streams[i].connection != id || id == deaf) continue;
    drop(i);
    break;
  }
  return 0;
}

const char *tvh_string(const cJSON *object, const char *name) {
  const char *text = cJSON_GetStringValue(cJSON_GetObjectItem(object, name));
  return text ? text : "";
}

double tvh_number(const cJSON *object, const char *name) {
  const cJSON *item = cJSON_GetObjectItem(object, name);
  return cJSON_IsNumber(item) ? item->valuedouble : 0;
}

int tvh_read_live_service(const char *service_uuid, struct tvh_live_service *service) {
  (void)service_uuid;
  (void)service;
  return 1;
}

void library_copy(struct library_snapshot *snapshot) {
  memset(snapshot, 0, sizeof *snapshot);
  snprintf(snapshot->channels[0].uuid, sizeof snapshot->channels[0].uuid, "blocked");
  snprintf(snapshot->channels[0].name, sizeof snapshot->channels[0].name, "Blocked");
  snprintf(snapshot->channels[1].uuid, sizeof snapshot->channels[1].uuid, "open");
  snprintf(snapshot->channels[1].name, sizeof snapshot->channels[1].name, "Open");
  snapshot->channel_count = 2;
}

int64_t monotonic_ms(void) {
  return clock_ms;
}

static void expect(int condition, const char *test, const char *what) {
  if (condition) return;
  printf("FAIL live_watch_stop_test: %s: %s\n", test, what);
  failures++;
}
