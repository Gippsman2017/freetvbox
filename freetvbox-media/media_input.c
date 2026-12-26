#include <errno.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "channel_io.h"
#include "fetch_client.h"
#include "media_input.h"
#include "text_lines.h"
#include "web_address.h"

#define BUFFER_BYTES 65536
#define TAIL_BYTES (4 * BUFFER_BYTES)
#define TITLE_PACKET_BYTES 4096
#define STATION_HEADER_BYTES 8192
#define FIRST_SOURCE 0
#define HOST_TEXT 64
#define PROBE_BYTES "5000000"
#define PROBE_US "5000000"
#define FILE_FORMATS "mov,mp4,m4a,3gp,3g2,mj2,matroska,webm,avi,mpegts,mpeg,mp3,aac,flac,ogg," \
  "wav,asf,flv,ac3,eac3,srt"
#define NETWORK_FORMATS FILE_FORMATS ",hls"

struct opened {
  int file;
  uint32_t source;
  uint32_t titles;
  int64_t position;
  int64_t length;
  uint8_t *tail;
};

static int channel = -1;
static uint32_t sources_open;
static int title_waits;
static int plays;
static uint32_t title_source;

static int read_headers(char *out, size_t size);
static int open_with(AVIOContext *io, const char *name, const char *formats,
  AVFormatContext **out);
static AVIOContext *make_io(struct opened *opened,
  int (*read_part)(void *, uint8_t *, int), int64_t (*seek_to)(void *, int64_t, int));
static int read_file(void *context, uint8_t *out, int size);
static int read_pipe(void *context, uint8_t *out, int size);
static int read_address(void *context, uint8_t *out, int size);
static int read_tail(struct opened *opened, uint8_t *out, int size);
static int fetch_part(struct opened *opened, int64_t offset, uint8_t *out, int size);
static int64_t seek_known(void *context, int64_t offset, int whence);
static int open_address(AVFormatContext *format, AVIOContext **io, const char *address, int flags,
  AVDictionary **options);
static int close_address(AVFormatContext *format, AVIOContext *io);
static void free_io(AVIOContext *io);

int media_input_open_file(int file, AVFormatContext **out) {
  AVIOContext *io = media_input_io_file(file);
  return io ? open_with(io, NULL, FILE_FORMATS, out) : AVERROR(ENOMEM);
}

int media_input_open_address(int fetch_channel, const char *address, AVFormatContext **out) {
  channel = fetch_channel;
  AVIOContext *io = NULL;
  const int result = open_address(NULL, &io, address, AVIO_FLAG_READ, NULL);
  return result < 0 ? result : open_with(io, address, NETWORK_FORMATS, out);
}

AVIOContext *media_input_io_file(int file) {
  struct opened *opened = av_mallocz(sizeof *opened);
  if (!opened) return NULL;
  opened->file = file;
  opened->length = lseek(file, 0, SEEK_END);
  const int seeks = opened->length >= 0;
  return make_io(opened, seeks ? read_file : read_pipe, seeks ? seek_known : NULL);
}

AVIOContext *media_input_io_address(int fetch_channel, const char *address) {
  channel = fetch_channel;
  AVIOContext *io = NULL;
  return open_address(NULL, &io, address, AVIO_FLAG_READ, NULL) < 0 ? NULL : io;
}

void media_input_io_close(AVIOContext *io) {
  free_io(io);
}

int media_input_take_title(char *out, size_t size) {
  char packet[TITLE_PACKET_BYTES];
  if (!title_waits) return -1;
  title_waits = 0;
  if (fetch_note(channel, FETCH_TITLE, title_source, packet, sizeof packet)) return -1;
  text_stream_title(packet, out, size);
  return 0;
}

void media_input_station(char *out, size_t size) {
  char headers[STATION_HEADER_BYTES];
  out[0] = 0;
  if (!read_headers(headers, sizeof headers)) text_station_name(headers, out, size);
}

void media_input_captions(const char *host, char *out, size_t size) {
  char headers[STATION_HEADER_BYTES];
  char address_host[HOST_TEXT];
  out[0] = 0;
  if (!host || read_headers(headers, sizeof headers)) return;
  text_caption_address(headers, out, size);
  if (web_address_host(out, address_host, sizeof address_host) || strcmp(address_host, host)) {
    out[0] = 0;
  }
}

void media_input_plays(void) {
  plays = 1;
}

void media_input_close(AVFormatContext **input) {
  if (!*input) return;
  AVIOContext *io = (*input)->pb;
  avformat_close_input(input);
  free_io(io);
}

static int read_headers(char *out, size_t size) {
  return channel < 0 || fetch_note(channel, FETCH_STATION, FIRST_SOURCE, out, size);
}

static int open_with(AVIOContext *io, const char *name, const char *formats,
  AVFormatContext **out) {
  AVFormatContext *input = avformat_alloc_context();
  if (!input) {
    free_io(io);
    return AVERROR(ENOMEM);
  }
  input->pb = io;
  input->io_open = open_address;
  input->io_close2 = close_address;
  input->flags |= AVFMT_FLAG_GENPTS;
  AVDictionary *options = NULL;
  av_dict_set(&options, "format_whitelist", formats, 0);
  av_dict_set(&options, "probesize", PROBE_BYTES, 0);
  av_dict_set(&options, "analyzeduration", PROBE_US, 0);
  av_dict_set(&options, "http_persistent", "0", 0);
  av_dict_set(&options, "http_multiple", "0", 0);
  av_dict_set(&options, "extension_picky", "0", 0);
  int result = avformat_open_input(&input, name, NULL, &options);
  av_dict_free(&options);
  if (result < 0) {
    free_io(io);
    return result;
  }
  result = avformat_find_stream_info(input, NULL);
  if (result < 0) media_input_close(&input);
  *out = input;
  return result;
}

static AVIOContext *make_io(struct opened *opened,
  int (*read_part)(void *, uint8_t *, int), int64_t (*seek_to)(void *, int64_t, int)) {
  uint8_t *buffer = av_malloc(BUFFER_BYTES);
  AVIOContext *io = buffer
    ? avio_alloc_context(buffer, BUFFER_BYTES, 0, opened, read_part, NULL, seek_to)
    : NULL;
  if (io) return io;
  av_free(buffer);
  av_free(opened);
  return NULL;
}

static int read_file(void *context, uint8_t *out, int size) {
  struct opened *opened = context;
  ssize_t got;
  do got = pread(opened->file, out, (size_t)size, opened->position);
  while (got < 0 && errno == EINTR);
  if (got < 0) return AVERROR(errno);
  opened->position += got;
  return got ? (int)got : AVERROR_EOF;
}

static int read_pipe(void *context, uint8_t *out, int size) {
  const struct opened *opened = context;
  ssize_t got;
  do got = read(opened->file, out, (size_t)size);
  while (got < 0 && errno == EINTR);
  if (got < 0) return AVERROR(errno);
  return got ? (int)got : AVERROR_EOF;
}

static int read_address(void *context, uint8_t *out, int size) {
  struct opened *opened = context;
  const int in_tail = opened->length > TAIL_BYTES &&
    opened->position >= opened->length - TAIL_BYTES;
  int got = in_tail ? read_tail(opened, out, size) : 0;
  if (!got) got = fetch_part(opened, opened->position, out, size);
  if (got > 0) opened->position += got;
  return got;
}

static int read_tail(struct opened *opened, uint8_t *out, int size) {
  const int64_t begins = opened->length - TAIL_BYTES;
  uint8_t *tail = opened->tail ? NULL : av_malloc(TAIL_BYTES);
  for (int used = 0; tail && used < TAIL_BYTES;) {
    const int got = fetch_part(opened, begins + used, tail + used, TAIL_BYTES - used);
    if (got <= 0) av_freep(&tail);
    else used += got;
  }
  if (tail) opened->tail = tail;
  if (!opened->tail) return 0;
  const int64_t left = opened->length - opened->position;
  if (left <= 0) return AVERROR_EOF;
  if (size > left) size = (int)left;
  memcpy(out, opened->tail + (opened->position - begins), (size_t)size);
  return size;
}

static int fetch_part(struct opened *opened, int64_t offset, uint8_t *out, int size) {
  if (size > FETCH_READ_LIMIT) size = FETCH_READ_LIMIT;
  const uint32_t action = plays && opened->source == FIRST_SOURCE
    ? FETCH_READ_PLAYING
    : FETCH_READ;
  const struct fetch_request request = {action, opened->source, offset, (uint32_t)size};
  struct fetch_reply reply;
  if (fetch_ask(channel, &request, NULL, &reply)) return AVERROR(EIO);
  if (reply.result <= 0) return reply.result ? reply.result : AVERROR_EOF;
  if (reply.result > size || channel_read(channel, out, (size_t)reply.result)) return AVERROR(EIO);
  if (reply.titles != opened->titles) {
    opened->titles = reply.titles;
    title_source = opened->source;
    title_waits = 1;
  }
  return reply.result;
}

static int64_t seek_known(void *context, int64_t offset, int whence) {
  struct opened *opened = context;
  if (whence & AVSEEK_SIZE) return opened->length;
  whence &= ~AVSEEK_FORCE;
  if (whence == SEEK_CUR) offset += opened->position;
  if (whence == SEEK_END) offset += opened->length;
  if (offset < 0 || offset > opened->length) return AVERROR(EINVAL);
  opened->position = offset;
  return offset;
}

static int open_address(AVFormatContext *format, AVIOContext **io, const char *address, int flags,
  AVDictionary **options) {
  (void)format;
  (void)options;
  const size_t size = strlen(address);
  if (channel < 0 || flags & AVIO_FLAG_WRITE || size >= FETCH_ADDRESS_LIMIT) {
    return AVERROR(EACCES);
  }
  uint32_t source = 0;
  while (source < FETCH_SOURCES && sources_open & 1U << source) source++;
  if (source == FETCH_SOURCES) return AVERROR(EMFILE);
  const struct fetch_request request = {FETCH_OPEN, source, 0, (uint32_t)size};
  struct fetch_reply reply;
  if (fetch_ask(channel, &request, address, &reply)) return AVERROR(EIO);
  if (reply.result < 0) return reply.result;
  struct opened *opened = av_mallocz(sizeof *opened);
  if (!opened) return AVERROR(ENOMEM);
  opened->file = -1;
  opened->source = source;
  opened->length = reply.length;
  *io = make_io(opened, read_address, reply.length > 0 ? seek_known : NULL);
  if (!*io) return AVERROR(ENOMEM);
  sources_open |= 1U << source;
  return 0;
}

static int close_address(AVFormatContext *format, AVIOContext *io) {
  (void)format;
  free_io(io);
  return 0;
}

static void free_io(AVIOContext *io) {
  if (!io) return;
  struct opened *opened = io->opaque;
  if (opened->file < 0) {
    struct fetch_reply reply;
    const struct fetch_request request = {FETCH_CLOSE, opened->source, 0, 0};
    fetch_ask(channel, &request, NULL, &reply);
    sources_open &= ~(1U << opened->source);
  }
  av_freep(&io->buffer);
  av_free(opened->tail);
  av_free(opened);
  avio_context_free(&io);
}
