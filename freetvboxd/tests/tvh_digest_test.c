#include <stdio.h>
#include <string.h>
#include "tvh_digest.h"

static int failures;

static void expect_text(const char *got, const char *wanted, const char *what) {
  if (!strcmp(got, wanted)) return;
  printf("FAIL tvh_digest_test: %s (got %s)\n", what, got);
  failures++;
}

int main(void) {
  char hex[DIGEST_HEX];
  digest_md5_hex("", hex);
  expect_text(hex, "d41d8cd98f00b204e9800998ecf8427e", "MD5 of nothing");
  digest_md5_hex("The quick brown fox jumps over the lazy dog", hex);
  expect_text(hex, "9e107d9d372bb6826bd81d3542a419d6", "MD5 of a sentence");
  digest_md5_hex("12345678901234567890123456789012345678901234567890123456789012345678901234567890",
    hex);
  expect_text(hex, "57edf4a22be3c955ac49da2e2107b67a", "MD5 across two blocks");
  char header[1024];
  const int built = digest_authorization("Digest realm=\"testrealm@host.com\", qop=\"auth,auth-int\", "
    "nonce=\"dcd98b7102dd2f0e8b11d0f600bfb0c093\", opaque=\"5ccc069c403ebaf9f0171e9517f40e41\"",
    "GET", "/dir/index.html", "Mufasa", "Circle Of Life", "0a4f113b", header, sizeof header);
  if (built || !strstr(header, "response=\"6629fae49393a05397450978507c4ef1\"")) {
    printf("FAIL tvh_digest_test: RFC 2617 example response (%s)\n", header);
    failures++;
  }
  if (!strstr(header, "opaque=\"5ccc069c403ebaf9f0171e9517f40e41\"") ||
    !strstr(header, "nc=00000001") || !strstr(header, "cnonce=\"0a4f113b\"")) {
    printf("FAIL tvh_digest_test: header fields\n");
    failures++;
  }
  if (!digest_authorization("Basic realm=\"x\"", "GET", "/", "a", "b", "c", header,
    sizeof header)) {
    printf("FAIL tvh_digest_test: a Basic challenge must not get a Digest answer\n");
    failures++;
  }
  if (failures) return 1;
  printf("tvh_digest_test: all passed\n");
  return 0;
}
