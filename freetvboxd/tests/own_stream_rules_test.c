#include <stdio.h>
#include <string.h>
#include "own_stream_rules.h"

static int failures;

static void test_ids(void);
static void test_public_addresses(void);
static void test_home_addresses(void);
static void test_other_schemes(void);
static void test_odd_addresses(void);
static void test_folded_text(void);
static void folds(const char *text, const char *wanted, const char *what);
static void refuses(const char *address);
static void expect(int condition, const char *what);

int main(void) {
  test_ids();
  test_public_addresses();
  test_home_addresses();
  test_other_schemes();
  test_odd_addresses();
  test_folded_text();
  if (failures) return 1;
  printf("own_stream_rules_test: ok\n");
  return 0;
}

static void test_ids(void) {
  expect(own_stream_id_good("stream-0123456789abcdef"), "a stream id");
  expect(!own_stream_id_good("stream-0123456789abcde"), "a short id");
  expect(!own_stream_id_good("stream-0123456789abcdeG"), "an id with other letters");
  expect(!own_stream_id_good("stream-../../etc/passwd"), "a path as an id");
  expect(!own_stream_is_id("0123456789abcdef0123456789abcdef"), "a TVHeadend id");
}

static void test_public_addresses(void) {
  static const char *const good[] = {
    "http://radio.example.com/live.mp3", "HTTPS://radio.example.com:8443/live?key=a%20b&c=d",
    "http://203.0.114.7:8000/", "http://8.8.8.8", "http://[2606:4700::1111]:80/live",
    "http://radio.example.com.:8000/;stream.mp3", "http://172.15.0.1/", "http://172.32.0.1/",
    "http://100.63.0.1/", "http://100.128.0.1/", "http://localhost.example.com/",
  };
  for (size_t i = 0; i < sizeof good / sizeof good[0]; i++) {
    expect(own_stream_address_good(good[i]), good[i]);
  }
}

static void test_home_addresses(void) {
  static const char *const home[] = {
    "http://127.0.0.1:9981/", "http://127.1/", "http://2130706433/", "http://0x7f.0.0.1/",
    "http://0177.0.0.1/", "http://0/", "http://192.168.1.1/", "http://10.0.0.1/", "http://10.1/",
    "http://172.16.0.1/", "http://172.31.255.255/", "http://100.64.0.1/",
    "http://100.127.255.255/", "http://169.254.169.254/latest/meta-data", "http://224.0.0.1/",
    "http://239.255.255.250:1900/", "http://255.255.255.255/", "http://192.0.0.8/",
    "http://198.18.0.1/", "http://3232235777/", "http://localhost/", "http://LOCALHOST./",
    "http://box.localhost/", "http://router/", "http://nas.local/", "http://nas.LOCAL./",
    "http://nas.lan/", "http://nas.home/", "http://nas.home.arpa/", "http://nas.internal/",
    "http://[::1]/", "http://[::]/", "http://[::ffff:127.0.0.1]/", "http://[::ffff:c0a8:0101]/",
    "http://[fe80::1]/", "http://[fd00::1]/", "http://[fc00::1]/", "http://[ff02::1]/",
    "http://[2002:c0a8:0101::1]/", "http://[2001:0:c0a8::1]/", "http://[64:ff9b::7f00:1]/",
  };
  for (size_t i = 0; i < sizeof home / sizeof home[0]; i++) refuses(home[i]);
}

static void test_other_schemes(void) {
  static const char *const others[] = {
    "file:///etc/passwd", "ftp://radio.example.com/", "rtsp://radio.example.com/",
    "pipe:///usr/bin/ffmpeg", "concat:http://a.example/|file:///etc/passwd", "data:text/plain,a",
    "udp://239.0.0.1:1234", "javascript:alert(1)", "//radio.example.com/", "radio.example.com",
    " http://radio.example.com/", "httpx://radio.example.com/", "http:/radio.example.com/", "",
  };
  for (size_t i = 0; i < sizeof others / sizeof others[0]; i++) refuses(others[i]);
}

static void test_odd_addresses(void) {
  static const char *const odd[] = {
    "http://", "http:///live", "http://user:secret@radio.example.com/",
    "http://radio.example.com@127.0.0.1/", "http://radio.example.com:0/",
    "http://radio.example.com:65536/", "http://radio.example.com:/", "http://radio.example.com:80a/",
    "http://radio.example.com/a b", "http://radio.example.com/a\nHost: x",
    "http://radio.example.com/a\r\n", "http://radio.example.com/\"x\"",
    "http://radio.example.com/<x>", "http://radio.example.com\\@127.0.0.1/",
    "http://radio..example.com/", "http://.example.com/", "http://\xc3\xa4.example.com/",
    "http://[2606:4700::1111/", "http://[2606:4700::1111]x/", "http://[v1.x]/",
    "http://%6cocalhost/", "http://127.0.0.1%2f.example.com/",
  };
  for (size_t i = 0; i < sizeof odd / sizeof odd[0]; i++) refuses(odd[i]);
  char longest[OWN_STREAM_ADDRESS_SIZE + 1];
  memset(longest, 'a', sizeof longest);
  memcpy(longest, "http://radio.example.com/", 25);
  longest[OWN_STREAM_ADDRESS_SIZE - 1] = 0;
  expect(own_stream_address_good(longest), "an address of 1024 bytes");
  longest[OWN_STREAM_ADDRESS_SIZE - 1] = 'a';
  longest[OWN_STREAM_ADDRESS_SIZE] = 0;
  refuses(longest);
}

static void test_folded_text(void) {
  folds("Harbour FM", "Harbour FM", "plain text");
  folds("  Harbour \t\r\n FM  ", "Harbour FM", "spaces and line ends");
  folds("Harbour\x1b[31m FM\x07", "Harbour [31m FM", "terminal codes");
  folds("a\xe2\x80\xae" "b\xe2\x81\xa6" "c", "abc", "marks that turn the text around");
  folds("a\xe2\x80\x8b" "b", "ab", "a space with no width");
  folds("Caf\xc3\xa9", "Caf\xc3\xa9", "accents");
  folds("a\xff\xfe" "b", "a b", "bytes that are not text");
  folds("a\xc0\xaf" "b", "a b", "an overlong slash");
  folds("a\xed\xa0\x80" "b", "a b", "half a surrogate pair");
  folds("a\xe2\x82", "a", "a letter cut in half");
  folds("\x01\x02", "", "only control characters");
  folds("<b>&\"'", "<b>&\"'", "marks that each screen escapes itself");
  char out[6];
  own_stream_fold_text("abcd\xc3\xa9", out, sizeof out);
  expect(!strcmp(out, "abcd"), "a cut never splits a letter");
  own_stream_fold_text("abcde fgh", out, sizeof out);
  expect(!strcmp(out, "abcde"), "a cut leaves no space at the end");
}

static void folds(const char *text, const char *wanted, const char *what) {
  char out[64];
  own_stream_fold_text(text, out, sizeof out);
  expect(!strcmp(out, wanted), what);
}

static void refuses(const char *address) {
  if (!own_stream_address_good(address)) return;
  fprintf(stderr, "own_stream_rules_test: took %s\n", address);
  failures++;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  fprintf(stderr, "own_stream_rules_test: %s\n", what);
  failures++;
}
