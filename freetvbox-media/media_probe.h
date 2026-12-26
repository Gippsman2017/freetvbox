#ifndef FREETVBOX_MEDIA_PROBE_H
#define FREETVBOX_MEDIA_PROBE_H

#include <stdio.h>
#include <libavformat/avformat.h>

struct media_probe_source {
  const char *station;
  const char *captions;
  const char *refusal;
};

void media_probe_write(const AVFormatContext *input, const struct media_probe_source *source,
  FILE *out);
void media_probe_write_refusal(const char *refusal, FILE *out);

#endif
