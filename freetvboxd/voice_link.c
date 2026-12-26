#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>
#include "voice_link.h"
#include "voice_protocol.h"

static int connect_to(const char *socket_path, int timeout_seconds);
static int send_clip(int connection, const int16_t *pcm, int count);
static int read_line(int connection, char *text, size_t size);
static int send_all(int connection, const void *data, size_t size);

enum voice_link_result voice_link_decode(const char *socket_path, const int16_t *pcm, int count,
  int timeout_seconds, char *text, size_t size) {
  text[0] = 0;
  if (count < 0 || count > VOICE_CLIP_SAMPLES_LIMIT) return VOICE_LINK_FAILED;
  const int connection = connect_to(socket_path, timeout_seconds);
  if (connection < 0) return VOICE_LINK_UNREACHABLE;
  const int failed = send_clip(connection, pcm, count) || read_line(connection, text, size);
  close(connection);
  return failed ? VOICE_LINK_FAILED : VOICE_LINK_TEXT;
}

static int connect_to(const char *socket_path, int timeout_seconds) {
  const int connection = socket(AF_UNIX, SOCK_STREAM, 0);
  if (connection < 0) return -1;
  const struct timeval timeout = {.tv_sec = timeout_seconds};
  setsockopt(connection, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
  setsockopt(connection, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout);
  struct sockaddr_un address = {.sun_family = AF_UNIX};
  strncpy(address.sun_path, socket_path, sizeof address.sun_path - 1);
  if (connect(connection, (struct sockaddr *)&address, sizeof address)) {
    close(connection);
    return -1;
  }
  return connection;
}

static int send_clip(int connection, const int16_t *pcm, int count) {
  uint8_t header[VOICE_HEADER_BYTES];
  memcpy(header, VOICE_MAGIC, 4);
  for (int i = 0; i < 4; i++) header[4 + i] = (uint8_t)((uint32_t)count >> (8 * i));
  if (send_all(connection, header, sizeof header)) return -1;
  uint8_t chunk[1024];
  for (int done = 0; done < count;) {
    int used = 0;
    for (; done < count && used + 2 <= (int)sizeof chunk; done++) {
      chunk[used++] = (uint8_t)((uint16_t)pcm[done] & 0xff);
      chunk[used++] = (uint8_t)((uint16_t)pcm[done] >> 8);
    }
    if (send_all(connection, chunk, (size_t)used)) return -1;
  }
  return 0;
}

static int read_line(int connection, char *text, size_t size) {
  size_t used = 0;
  for (;;) {
    char c;
    const ssize_t got = read(connection, &c, 1);
    if (got <= 0) return -1;
    if (c == '\n') break;
    if (used + 1 < size) text[used++] = c;
  }
  text[used] = 0;
  return 0;
}

static int send_all(int connection, const void *data, size_t size) {
  const uint8_t *bytes = data;
  while (size) {
    const ssize_t sent = send(connection, bytes, size, MSG_NOSIGNAL);
    if (sent <= 0) return -1;
    bytes += sent;
    size -= (size_t)sent;
  }
  return 0;
}
