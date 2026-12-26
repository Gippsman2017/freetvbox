#include <stdio.h>
#include <sys/socket.h>
#include <unistd.h>
#include "timeshift_readers.h"

static int failures;

static int ended(int player);
static void expect(int condition, const char *what);

int main(void) {
  int streamed[2];
  int finished[2];
  if (socketpair(AF_UNIX, SOCK_STREAM, 0, streamed)) return 1;
  if (socketpair(AF_UNIX, SOCK_STREAM, 0, finished)) return 1;
  expect(!timeshift_readers_add(streamed[0]), "a stream is noted");
  expect(!timeshift_readers_add(finished[0]), "and another one");
  timeshift_readers_remove(finished[0]);
  timeshift_readers_cut();
  expect(ended(streamed[1]), "a cut ends the stream that the player reads");
  expect(!ended(finished[1]), "and leaves a connection that is no longer a stream");
  timeshift_readers_remove(streamed[0]);
  for (int i = 0; i < 8; i++) expect(!timeshift_readers_add(100 + i), "eight streams have room");
  expect(timeshift_readers_add(200), "a ninth one is refused");
  if (failures) return 1;
  printf("timeshift readers: all passed\n");
  return 0;
}

static int ended(int player) {
  char byte;
  return recv(player, &byte, 1, MSG_DONTWAIT) == 0;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  failures++;
  printf("FAIL %s\n", what);
}
