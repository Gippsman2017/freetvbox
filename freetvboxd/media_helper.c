#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <limits.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#ifdef __linux__
#include <sys/prctl.h>
#endif
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#include "child_limits.h"
#include "child_output.h"
#include "games_runner.h"
#include "media_helper.h"

#define ROOT_FOLDER "/tmp/freetvbox-media"
#define ROOT_MODE 0555
#define NETWORK_FOLDER "/tmp/freetvbox-media-net"
#define NETWORK_MODE 0755
#define RESOLVER_FILE "/etc/resolv.conf"
#define CERTIFICATES_FILE "/tmp/sda1/freetvbox/alpine/etc/ssl/certs/ca-certificates.crt"
#define SERVERS_LIMIT_MS 65000
#define BROWSE_LIMIT_MS 65000
#define PICTURE_LIMIT_MS 25000
#define TEXT_LIMIT_MS 25000
#define SUBTITLES_LIMIT_MS 3000
#define TEXT_BYTES_LIMIT (4 * 1024 * 1024)
#define WORD_LIMIT 28
#define PROBE_LIMIT_MS 25000
#define FILES_PASSED 4
#define FIRST_SPARE_FILE 16
#define HIGHEST_FILE 1024
#define NUMBER_TEXT 24

static char data_folder[PATH_MAX];

static int find_program(char *out, size_t size);
static void add_network(char **words, int *count, const struct media_helper_input *input);
static void prepare_network(void);
static int read_text(const char *mode, int limit_ms, const struct media_helper_input *input,
  void *out, size_t size, size_t *used);
static int read_answer(char *const *words, int file, int limit_ms, void *out, size_t size,
  size_t *used);
static pid_t start(char *const *words, const int files[FILES_PASSED]);
static void run(const char *program, char *const *words, const int files[FILES_PASSED]);

void media_helper_prepare(const char *data_directory, const char *next_directory) {
  snprintf(data_folder, sizeof data_folder, "%s", data_directory);
  mkdir(ROOT_FOLDER, ROOT_MODE);
  if (!media_helper_sha256[0]) return;
  char program[PATH_MAX];
  if (!paired_program_choose(MEDIA_HELPER_NAME, data_directory, media_helper_sha256, program,
    sizeof program)) return;
  printf("FREETVBOXD MEDIA HELPER PLACED=%d\n", media_helper_place_from(next_directory));
}

int media_helper_place_from(const char *directory) {
  char waiting[PATH_MAX];
  snprintf(waiting, sizeof waiting, "%s/%s", directory, MEDIA_HELPER_NAME);
  return games_runner_matches(waiting, media_helper_sha256) &&
    !paired_program_place(MEDIA_HELPER_NAME, data_folder, directory, "");
}

int media_helper_ready(void) {
  char program[PATH_MAX];
  return !find_program(program, sizeof program);
}

int media_helper_probe(const struct media_helper_input *input, char *facts, size_t size) {
  char *words[WORD_LIMIT] = {MEDIA_HELPER_NAME, "probe", "--root", ROOT_FOLDER};
  int count = 4;
  add_network(words, &count, input);
  size_t used = 0;
  const int failed = read_answer(words, input->file, PROBE_LIMIT_MS, facts, size - 1, &used);
  facts[used] = 0;
  return failed || !used ? -1 : 0;
}

int media_helper_servers(char *out, size_t size) {
  prepare_network();
  char *const words[] = {MEDIA_HELPER_NAME, "servers", "--root", ROOT_FOLDER, "--network-root",
    NETWORK_FOLDER, NULL};
  size_t used = 0;
  const int failed = read_answer(words, -1, SERVERS_LIMIT_MS, out, size - 1, &used);
  out[used] = 0;
  return failed || !used ? -1 : 0;
}

int media_helper_browse(const char *control, const char *host, const char *object, int one_item,
  char *out, size_t size) {
  char *words[WORD_LIMIT] = {MEDIA_HELPER_NAME, one_item ? "item" : "browse", "--root",
    ROOT_FOLDER, "--object", (char *)object};
  int count = 6;
  const struct media_helper_input input = {-1, control, host, 0, NULL};
  add_network(words, &count, &input);
  size_t used = 0;
  const int failed = read_answer(words, -1, BROWSE_LIMIT_MS, out, size - 1, &used);
  out[used] = 0;
  return failed || !used ? -1 : 0;
}

int media_helper_picture(const struct media_helper_input *input, int width, int height, void *out,
  size_t size, size_t *used) {
  char wide[NUMBER_TEXT];
  char high[NUMBER_TEXT];
  snprintf(wide, sizeof wide, "%d", width);
  snprintf(high, sizeof high, "%d", height);
  char *words[WORD_LIMIT] = {MEDIA_HELPER_NAME, "picture", "--root", ROOT_FOLDER, "--width", wide,
    "--height", high};
  int count = 8;
  add_network(words, &count, input);
  return read_answer(words, input->file, PICTURE_LIMIT_MS, out, size, used);
}

int media_helper_text(const struct media_helper_input *input, void *out, size_t size,
  size_t *used) {
  return read_text("text", TEXT_LIMIT_MS, input, out, size, used);
}

int media_helper_subtitles(const struct media_helper_input *input, void *out, size_t size,
  size_t *used) {
  return read_text("subtitles", SUBTITLES_LIMIT_MS, input, out, size, used);
}

pid_t media_helper_exfat(const char *device, const char *folder) {
  char *const words[] = {MEDIA_HELPER_NAME, "exfat", ROOT_FOLDER, (char *)device, (char *)folder,
    NULL};
  return start(words, (const int[]){-1, -1, -1, -1});
}

pid_t media_helper_play(const struct media_helper_play *play) {
  char from[NUMBER_TEXT];
  char after[NUMBER_TEXT];
  char byte[NUMBER_TEXT];
  char audio[NUMBER_TEXT];
  char subtitle[NUMBER_TEXT];
  snprintf(from, sizeof from, "%" PRId64, play->from_ms);
  snprintf(after, sizeof after, "%" PRId64, play->after_ms);
  snprintf(byte, sizeof byte, "%" PRId64, play->at_byte);
  snprintf(audio, sizeof audio, "%d", play->audio);
  snprintf(subtitle, sizeof subtitle, "%d", play->subtitle);
  char *words[WORD_LIMIT] = {MEDIA_HELPER_NAME, "play", "--root", ROOT_FOLDER, "--from-ms", from,
    "--after-ms", after, "--at-byte", byte, "--audio", audio, "--subtitle", subtitle};
  int count = 14;
  if (play->sound_only) {
    words[count++] = "--sound-only";
    words[count++] = "1";
  }
  add_network(words, &count, &play->input);
  return start(words, (const int[]){play->input.file, play->output, -1, play->lines});
}

pid_t media_helper_lines(int input, int output) {
  char *const words[] = {MEDIA_HELPER_NAME, "lines", "--root", ROOT_FOLDER, NULL};
  return start(words, (const int[]){input, output, -1, -1});
}

void media_helper_stop(pid_t child) {
  if (child > 0) kill(child, SIGKILL);
}

int media_helper_wait(pid_t child) {
  int status = 0;
  while (waitpid(child, &status, 0) < 0) if (errno != EINTR) return -1;
  return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
}

static void add_network(char **words, int *count, const struct media_helper_input *input) {
  if (!input->address) return;
  prepare_network();
  words[(*count)++] = "--address";
  words[(*count)++] = (char *)input->address;
  words[(*count)++] = "--network-root";
  words[(*count)++] = NETWORK_FOLDER;
  if (input->public_only) {
    words[(*count)++] = "--public-only";
    words[(*count)++] = "1";
  }
  if (input->refused_host && input->refused_host[0]) {
    words[(*count)++] = "--refused-host";
    words[(*count)++] = (char *)input->refused_host;
  }
  if (!input->host) return;
  words[(*count)++] = "--only-host";
  words[(*count)++] = (char *)input->host;
}

static void prepare_network(void) {
  static pthread_mutex_t one_at_a_time = PTHREAD_MUTEX_INITIALIZER;
  pthread_mutex_lock(&one_at_a_time);
  mkdir(NETWORK_FOLDER, NETWORK_MODE);
  mkdir(NETWORK_FOLDER "/etc", NETWORK_MODE);
  if (!games_runner_copy(RESOLVER_FILE, NETWORK_FOLDER "/resolv.new")) {
    rename(NETWORK_FOLDER "/resolv.new", NETWORK_FOLDER RESOLVER_FILE);
  }
  if (access(NETWORK_FOLDER "/etc/ca.pem", R_OK)) {
    if (!games_runner_copy(CERTIFICATES_FILE, NETWORK_FOLDER "/ca.new")) {
      rename(NETWORK_FOLDER "/ca.new", NETWORK_FOLDER "/etc/ca.pem");
    }
  }
  pthread_mutex_unlock(&one_at_a_time);
}

static int read_text(const char *mode, int limit_ms, const struct media_helper_input *input,
  void *out, size_t size, size_t *used) {
  char limit[NUMBER_TEXT];
  *used = 0;
  if (!input->address || !size) return -1;
  snprintf(limit, sizeof limit, "%zu", size < TEXT_BYTES_LIMIT ? size : TEXT_BYTES_LIMIT);
  char *words[WORD_LIMIT] = {MEDIA_HELPER_NAME, (char *)mode, "--root", ROOT_FOLDER, "--limit",
    limit};
  int count = 6;
  add_network(words, &count, input);
  return read_answer(words, -1, limit_ms, out, size, used) || !*used ? -1 : 0;
}

static int read_answer(char *const *words, int file, int limit_ms, void *out, size_t size,
  size_t *used) {
  int answer[2];
  *used = 0;
  if (pipe(answer)) return -1;
  fcntl(answer[0], F_SETFD, FD_CLOEXEC);
  fcntl(answer[1], F_SETFD, FD_CLOEXEC);
  const pid_t child = start(words, (const int[]){file, answer[1], -1, -1});
  close(answer[1]);
  const int failed = child < 0 ||
    child_output_read_bytes(child, answer[0], limit_ms, out, size, used);
  close(answer[0]);
  return failed ? -1 : 0;
}

static int find_program(char *out, size_t size) {
  const int answer = paired_program_choose(MEDIA_HELPER_NAME, data_folder, media_helper_sha256,
    out, size);
  return answer == GAMES_RUNNER_MISSING || (answer == GAMES_RUNNER_MISMATCH &&
    media_helper_sha256[0]);
}

static pid_t start(char *const *words, const int files[FILES_PASSED]) {
  char program[PATH_MAX];
  if (find_program(program, sizeof program)) return -1;
  const pid_t child = fork();
  if (!child) run(program, words, files);
  return child;
}

static void run(const char *program, char *const *words, const int files[FILES_PASSED]) {
  int spare[FILES_PASSED];
  const int nothing = open("/dev/null", O_RDWR);
  for (int i = 0; i < FILES_PASSED; i++) {
    spare[i] = fcntl(files[i] < 0 ? nothing : files[i], F_DUPFD, FIRST_SPARE_FILE);
    if (spare[i] < 0) _exit(126);
  }
  for (int i = 0; i < FILES_PASSED; i++) if (dup2(spare[i], i) != i) _exit(126);
  for (int file = FILES_PASSED; file < HIGHEST_FILE; file++) close(file);
  const struct sigaction usual = {.sa_handler = SIG_DFL};
  sigaction(SIGPIPE, &usual, NULL);
  child_limits_expendable(CHILD_LIMITS_NO_ADDRESS_LIMIT);
#ifdef __linux__
  prctl(PR_SET_PDEATHSIG, SIGKILL);
#endif
  char *const environment[] = {NULL};
  execve(program, words, environment);
  _exit(127);
}
