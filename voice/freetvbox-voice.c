#include <errno.h>
#include <signal.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include "sherpa-onnx/c-api.h"
#include "voice_protocol.h"

#define PATH_BYTES 512
#define LOWEST_PRIORITY 19
#define CLIENT_TIMEOUT_SECONDS 5
#define BACKLOG 4

static const SherpaOnnxOfflineRecognizer *recognizer;

static int load_recognizer(const char *kit);
static int decode_wav(const char *path);
static int serve(const char *socket_path);
static void answer(int client);
static int decode(const int16_t *pcm, uint32_t count, char *text, size_t size);
static int read_exact(int fd, void *buffer, size_t size);
static int write_exact(int fd, const void *buffer, size_t size);
static uint32_t read_le32(const uint8_t *bytes);
static long long monotonic_ms(void);
static void say(const char *format, ...);

int main(int argc, char **argv) {
  setvbuf(stdout, NULL, _IOLBF, 0);
  signal(SIGPIPE, SIG_IGN);
  if (argc != 3 && !(argc == 4 && !strcmp(argv[2], "--wav"))) {
    fprintf(stderr, "usage: freetvbox-voice <kit> <socket>\n"
      "       freetvbox-voice <kit> --wav <file.wav>\n");
    return 2;
  }
  setpriority(PRIO_PROCESS, 0, LOWEST_PRIORITY);
  if (load_recognizer(argv[1])) return 1;
  if (argc == 4) return decode_wav(argv[3]);
  return serve(argv[2]);
}

static int load_recognizer(const char *kit) {
  char encoder[PATH_BYTES];
  char decoder[PATH_BYTES];
  char tokens[PATH_BYTES];
  snprintf(encoder, sizeof encoder, "%s/encoder_model.ort", kit);
  snprintf(decoder, sizeof decoder, "%s/decoder_model_merged.ort", kit);
  snprintf(tokens, sizeof tokens, "%s/tokens.txt", kit);
  SherpaOnnxOfflineRecognizerConfig config;
  memset(&config, 0, sizeof config);
  config.feat_config.sample_rate = VOICE_SAMPLE_RATE;
  config.feat_config.feature_dim = 80;
  config.model_config.moonshine.encoder = encoder;
  config.model_config.moonshine.merged_decoder = decoder;
  config.model_config.tokens = tokens;
  config.model_config.num_threads = 1;
  config.model_config.provider = "cpu";
  config.decoding_method = "greedy_search";
  const long long started = monotonic_ms();
  recognizer = SherpaOnnxCreateOfflineRecognizer(&config);
  if (!recognizer) {
    say("MODEL_FAILED kit=%s", kit);
    return 1;
  }
  say("MODEL_LOADED ms=%lld", monotonic_ms() - started);
  return 0;
}

static int decode_wav(const char *path) {
  const SherpaOnnxWave *wave = SherpaOnnxReadWave(path);
  if (!wave) {
    say("WAV_FAILED %s", path);
    return 1;
  }
  int16_t *pcm = malloc((size_t)wave->num_samples * sizeof *pcm);
  if (!pcm) return 1;
  for (int32_t i = 0; i < wave->num_samples; i++) {
    const float sample = wave->samples[i] * 32768.0f;
    pcm[i] = (int16_t)(sample > 32767.0f ? 32767 : sample < -32768.0f ? -32768 : sample);
  }
  char text[VOICE_TEXT_BYTES];
  const int failed = decode(pcm, (uint32_t)wave->num_samples, text, sizeof text);
  printf("%s\n", text);
  free(pcm);
  SherpaOnnxFreeWave(wave);
  return failed;
}

static int serve(const char *socket_path) {
  const int listener = socket(AF_UNIX, SOCK_STREAM, 0);
  if (listener < 0) return 1;
  struct sockaddr_un address = {.sun_family = AF_UNIX};
  snprintf(address.sun_path, sizeof address.sun_path, "%s", socket_path);
  unlink(socket_path);
  if (bind(listener, (struct sockaddr *)&address, sizeof address) || listen(listener, BACKLOG)) {
    say("SOCKET_FAILED %s errno=%d", socket_path, errno);
    return 1;
  }
  chmod(socket_path, 0600);
  say("READY socket=%s", socket_path);
  for (;;) {
    const int client = accept(listener, NULL, NULL);
    if (client < 0) continue;
    const struct timeval timeout = {.tv_sec = CLIENT_TIMEOUT_SECONDS};
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
    setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout);
    answer(client);
    close(client);
  }
}

static void answer(int client) {
  static int16_t pcm[VOICE_CLIP_SAMPLES_LIMIT];
  uint8_t header[VOICE_HEADER_BYTES];
  if (read_exact(client, header, sizeof header)) return;
  const uint32_t count = read_le32(header + 4);
  if (memcmp(header, VOICE_MAGIC, 4) || count > VOICE_CLIP_SAMPLES_LIMIT) {
    say("BAD_REQUEST samples=%u", count);
    return;
  }
  if (read_exact(client, pcm, count * sizeof *pcm)) {
    say("SHORT_CLIP samples=%u", count);
    return;
  }
  char text[VOICE_TEXT_BYTES];
  decode(pcm, count, text, sizeof text);
  const size_t length = strlen(text);
  text[length] = '\n';
  write_exact(client, text, length + 1);
}

static int decode(const int16_t *pcm, uint32_t count, char *text, size_t size) {
  text[0] = 0;
  float *samples = malloc((count ? count : 1) * sizeof *samples);
  if (!samples) return 1;
  for (uint32_t i = 0; i < count; i++) samples[i] = (float)pcm[i] / 32768.0f;
  const long long started = monotonic_ms();
  const SherpaOnnxOfflineStream *stream = SherpaOnnxCreateOfflineStream(recognizer);
  SherpaOnnxAcceptWaveformOffline(stream, VOICE_SAMPLE_RATE, samples, (int32_t)count);
  SherpaOnnxDecodeOfflineStream(recognizer, stream);
  const SherpaOnnxOfflineRecognizerResult *result = SherpaOnnxGetOfflineStreamResult(stream);
  if (result && result->text) {
    size_t used = 0;
    for (const char *c = result->text; *c && used + 1 < size; c++) {
      if (*c == '\n' || *c == '\r') continue;
      text[used++] = *c;
    }
    text[used] = 0;
  }
  if (result) SherpaOnnxDestroyOfflineRecognizerResult(result);
  SherpaOnnxDestroyOfflineStream(stream);
  free(samples);
  say("DECODED samples=%u ms=%lld text=\"%s\"", count, monotonic_ms() - started, text);
  return 0;
}

static int read_exact(int fd, void *buffer, size_t size) {
  uint8_t *bytes = buffer;
  while (size) {
    const ssize_t got = read(fd, bytes, size);
    if (got <= 0) return 1;
    bytes += got;
    size -= (size_t)got;
  }
  return 0;
}

static int write_exact(int fd, const void *buffer, size_t size) {
  const uint8_t *bytes = buffer;
  while (size) {
    const ssize_t sent = write(fd, bytes, size);
    if (sent <= 0) return 1;
    bytes += sent;
    size -= (size_t)sent;
  }
  return 0;
}

static uint32_t read_le32(const uint8_t *bytes) {
  return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 | (uint32_t)bytes[2] << 16 |
    (uint32_t)bytes[3] << 24;
}

static long long monotonic_ms(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (long long)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

static void say(const char *format, ...) {
  char text[VOICE_TEXT_BYTES * 2];
  va_list arguments;
  va_start(arguments, format);
  vsnprintf(text, sizeof text, format, arguments);
  va_end(arguments);
  printf("FREETVBOX_VOICE %s\n", text);
}
