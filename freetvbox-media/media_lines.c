#include <inttypes.h>
#include <stdio.h>
#include <string.h>
#include "channel_io.h"
#include "media_lines.h"
#include "media_tracks.h"
#include "text_lines.h"

#define LINE_BYTES (TEXT_LINE_LIMIT * 2 + 64)
#define CUE_DEFAULT_MS 4000
#define CUE_LONGEST_MS 30000
#define CUE_TOTAL_LIMIT 20000
#define MOV_TEXT_HEADER_BYTES 2

static void fold_line_breaks(const char *in, char *out, size_t size);

void media_lines_note(int file, const char *word, int64_t ms) {
  char line[64];
  const int size = snprintf(line, sizeof line, "%s %" PRId64 "\n", word, ms);
  channel_write(file, line, (size_t)size);
}

void media_lines_title(int file, const char *title) {
  char line[TEXT_TITLE_LIMIT + 16];
  const int size = snprintf(line, sizeof line, "title %s\n", title);
  if (size > 0 && size < (int)sizeof line) channel_write(file, line, (size_t)size);
}

void media_lines_kind(int file, int video) {
  const char *line = video ? "kind video\n" : "kind music\n";
  channel_write(file, line, strlen(line));
}

void media_lines_refusal(int file, const char *word) {
  char line[64];
  const int size = snprintf(line, sizeof line, "refused %s\n", word);
  if (size > 0 && size < (int)sizeof line) channel_write(file, line, (size_t)size);
}

void media_lines_cue(int file, const AVStream *stream, const AVPacket *packet, int64_t origin) {
  if (packet->pts == AV_NOPTS_VALUE) return;
  const enum AVCodecID codec = stream->codecpar->codec_id;
  const int skipped = codec == AV_CODEC_ID_MOV_TEXT ? MOV_TEXT_HEADER_BYTES : 0;
  if (packet->size <= skipped) return;
  size_t size = (size_t)(packet->size - skipped);
  if (skipped) {
    const size_t said = (size_t)packet->data[0] << 8 | packet->data[1];
    if (said < size) size = said;
  }
  char text[TEXT_LINE_LIMIT];
  text_plain_subtitle((const char *)packet->data + skipped, size,
    media_tracks_subtitle_fields(codec), text, sizeof text);
  if (!text[0]) return;
  char folded[TEXT_LINE_LIMIT * 2];
  fold_line_breaks(text, folded, sizeof folded);
  const int64_t start_ms = av_rescale_q(packet->pts, stream->time_base, (AVRational){1, 1000}) -
    origin / 1000;
  int64_t length_ms = av_rescale_q(packet->duration, stream->time_base, (AVRational){1, 1000});
  if (length_ms <= 0) length_ms = CUE_DEFAULT_MS;
  if (length_ms > CUE_LONGEST_MS) length_ms = CUE_LONGEST_MS;
  char line[LINE_BYTES];
  const int used = snprintf(line, sizeof line, "cue %" PRId64 " %" PRId64 " %s\n", start_ms,
    start_ms + length_ms, folded);
  if (used > 0 && used < (int)sizeof line) channel_write(file, line, (size_t)used);
}

int media_lines_write_all(AVFormatContext *input, int file) {
  struct media_tracks tracks;
  media_tracks_read(input, &tracks);
  if (!tracks.subtitle_count) return -1;
  AVPacket *packet = av_packet_alloc();
  if (!packet) return -1;
  for (int count = 0; count < CUE_TOTAL_LIMIT && av_read_frame(input, packet) >= 0; count++) {
    if (packet->stream_index == tracks.subtitles[0]) {
      media_lines_cue(file, input->streams[packet->stream_index], packet, 0);
    }
    av_packet_unref(packet);
  }
  av_packet_free(&packet);
  return 0;
}

static void fold_line_breaks(const char *in, char *out, size_t size) {
  size_t used = 0;
  for (; *in && used + 2 < size; in++) {
    if (*in == '\n' || *in == '\\') {
      out[used++] = '\\';
      out[used++] = *in == '\n' ? 'n' : '\\';
    } else out[used++] = *in;
  }
  out[used] = 0;
}
