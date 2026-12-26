#ifndef FREETVBOX_TVH_DIGEST_H
#define FREETVBOX_TVH_DIGEST_H

#include <stddef.h>

#define DIGEST_HEX 33

void digest_md5_hex(const char *text, char out[DIGEST_HEX]);
int digest_authorization(const char *challenge, const char *method, const char *uri,
  const char *username, const char *password, const char *cnonce, char *out, size_t size);
int tvh_digest_call(unsigned address, int port, const char *method, const char *path,
  const char *form, const char *username, const char *password, char **body);

#endif
