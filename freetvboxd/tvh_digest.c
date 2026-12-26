#define _GNU_SOURCE
#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>
#include "tvh_digest.h"

#define FIELD_LIMIT 256
#define HEADER_LIMIT 2048
#define RESPONSE_LIMIT (1024 * 1024)
#define TIMEOUT_SECONDS 10

struct md5 {
  uint32_t state[4];
  uint64_t length;
  unsigned char block[64];
  size_t used;
};

static const uint32_t md5_sines[64] = {
  0xd76aa478, 0xe8c7b756, 0x242070db, 0xc1bdceee, 0xf57c0faf, 0x4787c62a, 0xa8304613, 0xfd469501,
  0x698098d8, 0x8b44f7af, 0xffff5bb1, 0x895cd7be, 0x6b901122, 0xfd987193, 0xa679438e, 0x49b40821,
  0xf61e2562, 0xc040b340, 0x265e5a51, 0xe9b6c7aa, 0xd62f105d, 0x02441453, 0xd8a1e681, 0xe7d3fbc8,
  0x21e1cde6, 0xc33707d6, 0xf4d50d87, 0x455a14ed, 0xa9e3e905, 0xfcefa3f8, 0x676f02d9, 0x8d2a4c8a,
  0xfffa3942, 0x8771f681, 0x6d9d6122, 0xfde5380c, 0xa4beea44, 0x4bdecfa9, 0xf6bb4b60, 0xbebfbc70,
  0x289b7ec6, 0xeaa127fa, 0xd4ef3085, 0x04881d05, 0xd9d4d039, 0xe6db99e5, 0x1fa27cf8, 0xc4ac5665,
  0xf4292244, 0x432aff97, 0xab9423a7, 0xfc93a039, 0x655b59c3, 0x8f0ccc92, 0xffeff47d, 0x85845dd1,
  0x6fa87e4f, 0xfe2ce6e0, 0xa3014314, 0x4e0811a1, 0xf7537e82, 0xbd3af235, 0x2ad7d2bb, 0xeb86d391,
};
static const unsigned md5_shifts[64] = {
  7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22, 7, 12, 17, 22,
  5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20, 5, 9, 14, 20,
  4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23, 4, 11, 16, 23,
  6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21, 6, 10, 15, 21,
};

static void md5_start(struct md5 *md5);
static void md5_add(struct md5 *md5, const void *data, size_t size);
static void md5_finish(struct md5 *md5, unsigned char out[16]);
static void md5_block(struct md5 *md5, const unsigned char *block);
static int challenge_field(const char *challenge, const char *name, char *out, size_t size);
static int send_once(unsigned address, int port, const char *method, const char *path,
  const char *form, const char *authorization, char **response);
static int status_of(const char *response);
static int header_of(const char *response, const char *name, char *out, size_t size);
static void random_hex(char *out, size_t bytes);

void digest_md5_hex(const char *text, char out[DIGEST_HEX]) {
  struct md5 md5;
  unsigned char hash[16];
  md5_start(&md5);
  md5_add(&md5, text, strlen(text));
  md5_finish(&md5, hash);
  for (int i = 0; i < 16; i++) snprintf(out + i * 2, 3, "%02x", hash[i]);
}

int digest_authorization(const char *challenge, const char *method, const char *uri,
  const char *username, const char *password, const char *cnonce, char *out, size_t size) {
  char realm[FIELD_LIMIT] = "";
  char nonce[FIELD_LIMIT] = "";
  char opaque[FIELD_LIMIT] = "";
  char qop[FIELD_LIMIT] = "";
  char algorithm[FIELD_LIMIT] = "MD5";
  if (strncasecmp(challenge, "Digest", 6)) return -1;
  if (challenge_field(challenge, "realm", realm, sizeof realm) ||
    challenge_field(challenge, "nonce", nonce, sizeof nonce)) return -1;
  challenge_field(challenge, "opaque", opaque, sizeof opaque);
  challenge_field(challenge, "qop", qop, sizeof qop);
  challenge_field(challenge, "algorithm", algorithm, sizeof algorithm);
  if (strcasecmp(algorithm, "MD5")) return -1;
  const int with_qop = strstr(qop, "auth") != NULL;
  char text[3 * FIELD_LIMIT + 128];
  char first[DIGEST_HEX];
  char second[DIGEST_HEX];
  char answer[DIGEST_HEX];
  snprintf(text, sizeof text, "%s:%s:%s", username, realm, password);
  digest_md5_hex(text, first);
  memset(text, 0, sizeof text);
  snprintf(text, sizeof text, "%s:%s", method, uri);
  digest_md5_hex(text, second);
  if (with_qop) {
    snprintf(text, sizeof text, "%s:%s:00000001:%s:auth:%s", first, nonce, cnonce, second);
  } else snprintf(text, sizeof text, "%s:%s:%s", first, nonce, second);
  digest_md5_hex(text, answer);
  int written = snprintf(out, size, "Digest username=\"%s\", realm=\"%s\", nonce=\"%s\", "
    "uri=\"%s\", algorithm=MD5, response=\"%s\"", username, realm, nonce, uri, answer);
  if (written > 0 && (size_t)written < size && opaque[0]) {
    written += snprintf(out + written, size - (size_t)written, ", opaque=\"%s\"", opaque);
  }
  if (written > 0 && (size_t)written < size && with_qop) {
    written += snprintf(out + written, size - (size_t)written,
      ", qop=auth, nc=00000001, cnonce=\"%s\"", cnonce);
  }
  return written > 0 && (size_t)written < size ? 0 : -1;
}

int tvh_digest_call(unsigned address, int port, const char *method, const char *path,
  const char *form, const char *username, const char *password, char **body) {
  if (body) *body = NULL;
  char *response = NULL;
  int status = send_once(address, port, method, path, form, NULL, &response);
  char challenge[HEADER_LIMIT];
  if (status == 401 && !header_of(response, "WWW-Authenticate", challenge, sizeof challenge)) {
    free(response);
    response = NULL;
    char cnonce[17];
    random_hex(cnonce, 8);
    char authorization[HEADER_LIMIT];
    status = digest_authorization(challenge, method, path, username, password, cnonce,
      authorization, sizeof authorization)
      ? 401
      : send_once(address, port, method, path, form, authorization, &response);
    memset(authorization, 0, sizeof authorization);
  }
  const char *start = response ? strstr(response, "\r\n\r\n") : NULL;
  if (body && status == 200 && start) {
    *body = strdup(start + 4);
  }
  free(response);
  return status;
}

static int send_once(unsigned address, int port, const char *method, const char *path,
  const char *form, const char *authorization, char **response) {
  const int fd = socket(AF_INET, SOCK_STREAM, 0);
  if (fd < 0) return -1;
  struct timeval timeout = {TIMEOUT_SECONDS, 0};
  setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
  setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof timeout);
  struct sockaddr_in peer = {0};
  peer.sin_family = AF_INET;
  peer.sin_port = htons((uint16_t)port);
  peer.sin_addr.s_addr = htonl(address);
  if (connect(fd, (struct sockaddr *)&peer, sizeof peer)) {
    close(fd);
    return -1;
  }
  char header[HEADER_LIMIT + 512];
  const size_t form_length = form ? strlen(form) : 0;
  const int length = snprintf(header, sizeof header, "%s %s HTTP/1.0\r\nHost: tvheadend\r\n"
    "Connection: close\r\n%s%s%s%s", method, path, authorization ? "Authorization: " : "",
    authorization ? authorization : "", authorization ? "\r\n" : "",
    form ? "Content-Type: application/x-www-form-urlencoded\r\n" : "");
  char tail[64];
  const int tail_length = snprintf(tail, sizeof tail, "Content-Length: %zu\r\n\r\n", form_length);
  const int failed = length < 0 || length >= (int)sizeof header ||
    write(fd, header, (size_t)length) != length ||
    write(fd, tail, (size_t)tail_length) != tail_length ||
    (form_length && write(fd, form, form_length) != (ssize_t)form_length);
  memset(header, 0, sizeof header);
  if (failed) {
    close(fd);
    return -1;
  }
  size_t capacity = 65536;
  size_t used = 0;
  char *text = malloc(capacity + 1);
  for (ssize_t got = 1; text && got > 0;) {
    if (used == capacity) {
      if (capacity >= RESPONSE_LIMIT) break;
      capacity *= 2;
      char *grown = realloc(text, capacity + 1);
      if (!grown) break;
      text = grown;
    }
    got = read(fd, text + used, capacity - used);
    if (got > 0) used += (size_t)got;
  }
  close(fd);
  if (!text) return -1;
  text[used] = 0;
  *response = text;
  return status_of(text);
}

static int status_of(const char *response) {
  int status = -1;
  return sscanf(response, "HTTP/1.%*d %d", &status) == 1 ? status : -1;
}

static int header_of(const char *response, const char *name, char *out, size_t size) {
  const char *end = strstr(response, "\r\n\r\n");
  const size_t length = strlen(name);
  for (const char *line = strstr(response, "\r\n"); line && (!end || line < end);
    line = strstr(line + 2, "\r\n")) {
    if (strncasecmp(line + 2, name, length) || line[2 + length] != ':') continue;
    const char *value = line + 3 + length;
    while (*value == ' ') value++;
    const size_t value_length = strcspn(value, "\r\n");
    if (value_length >= size) return -1;
    memcpy(out, value, value_length);
    out[value_length] = 0;
    return 0;
  }
  return -1;
}

static int challenge_field(const char *challenge, const char *name, char *out, size_t size) {
  const size_t length = strlen(name);
  for (const char *at = challenge; (at = strcasestr(at, name)); at += length) {
    const char before = at == challenge ? ' ' : at[-1];
    if ((before != ' ' && before != ',') || at[length] != '=') continue;
    const char *value = at + length + 1;
    const int quoted = *value == '"';
    if (quoted) value++;
    const size_t value_length = quoted ? strcspn(value, "\"") : strcspn(value, ", ");
    if (value_length >= size) return -1;
    memcpy(out, value, value_length);
    out[value_length] = 0;
    return 0;
  }
  return -1;
}

static void random_hex(char *out, size_t bytes) {
  unsigned char data[32] = {0};
  const int fd = open("/dev/urandom", O_RDONLY);
  if (fd >= 0) {
    if (read(fd, data, bytes) < 0) memset(data, 0, sizeof data);
    close(fd);
  }
  for (size_t i = 0; i < bytes; i++) snprintf(out + i * 2, 3, "%02x", data[i]);
}

static void md5_start(struct md5 *md5) {
  md5->state[0] = 0x67452301;
  md5->state[1] = 0xefcdab89;
  md5->state[2] = 0x98badcfe;
  md5->state[3] = 0x10325476;
  md5->length = 0;
  md5->used = 0;
}

static void md5_add(struct md5 *md5, const void *data, size_t size) {
  const unsigned char *bytes = data;
  md5->length += size;
  while (size--) {
    md5->block[md5->used++] = *bytes++;
    if (md5->used == 64) {
      md5_block(md5, md5->block);
      md5->used = 0;
    }
  }
}

static void md5_finish(struct md5 *md5, unsigned char out[16]) {
  const uint64_t bits = md5->length * 8;
  const unsigned char pad = 0x80;
  const unsigned char zero = 0;
  md5_add(md5, &pad, 1);
  while (md5->used != 56) md5_add(md5, &zero, 1);
  unsigned char length[8];
  for (int i = 0; i < 8; i++) length[i] = (unsigned char)(bits >> (8 * i));
  md5_add(md5, length, 8);
  for (int i = 0; i < 16; i++) out[i] = (unsigned char)(md5->state[i / 4] >> (8 * (i % 4)));
}

static void md5_block(struct md5 *md5, const unsigned char *block) {
  uint32_t words[16];
  for (int i = 0; i < 16; i++) {
    words[i] = (uint32_t)block[i * 4] | (uint32_t)block[i * 4 + 1] << 8 |
      (uint32_t)block[i * 4 + 2] << 16 | (uint32_t)block[i * 4 + 3] << 24;
  }
  uint32_t a = md5->state[0], b = md5->state[1], c = md5->state[2], d = md5->state[3];
  for (int i = 0; i < 64; i++) {
    uint32_t mix;
    int index;
    if (i < 16) {
      mix = (b & c) | (~b & d);
      index = i;
    } else if (i < 32) {
      mix = (d & b) | (~d & c);
      index = (5 * i + 1) % 16;
    } else if (i < 48) {
      mix = b ^ c ^ d;
      index = (3 * i + 5) % 16;
    } else {
      mix = c ^ (b | ~d);
      index = (7 * i) % 16;
    }
    const uint32_t rotated = a + mix + md5_sines[i] + words[index];
    a = d;
    d = c;
    c = b;
    b += (rotated << md5_shifts[i]) | (rotated >> (32 - md5_shifts[i]));
  }
  md5->state[0] += a;
  md5->state[1] += b;
  md5->state[2] += c;
  md5->state[3] += d;
}
