#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include "child_output.h"
#include "monotonic.h"

static int failures;

static void expect(int ok, const char *what) {
  if (ok) return;
  failures++;
  printf("FAILED %s\n", what);
}

static pid_t start(int *output, const char *text, int closes_output, int stays) {
  int pipes[2];
  if (pipe(pipes)) return -1;
  const pid_t child = fork();
  if (!child) {
    close(pipes[0]);
    if (write(pipes[1], text, strlen(text)) < 0) _exit(1);
    if (closes_output) close(pipes[1]);
    while (stays) pause();
    _exit(0);
  }
  close(pipes[1]);
  *output = pipes[0];
  return child;
}

static void check(const char *name, int closes_output, int stays) {
  char out[32];
  int output = -1;
  const pid_t child = start(&output, "200 5\n", closes_output, stays);
  const int64_t began = monotonic_ms();
  const int stuck = child_output_read(child, output, stays ? 300 : 20000, out, sizeof out);
  close(output);
  expect(stuck == stays, name);
  expect(!strcmp(out, "200 5\n"), "the output is kept");
  expect(monotonic_ms() - began < 15000, "the wait ends");
  expect(waitpid(child, NULL, WNOHANG) < 0 && errno == ECHILD, "the child is gone");
}

static void check_full_buffer(void) {
  char out[4];
  int output = -1;
  size_t used = 0;
  const pid_t child = start(&output, "200 5 and more", 0, 1);
  const int64_t began = monotonic_ms();
  expect(child_output_read_bytes(child, output, 20000, out, sizeof out, &used) == 1 &&
    used == sizeof out, "an answer that is too long is a failure");
  close(output);
  expect(monotonic_ms() - began < 10000, "and ends at once");
  const pid_t exact = start(&output, "200 ", 0, 0);
  expect(!child_output_read_bytes(exact, output, 20000, out, sizeof out, &used) &&
    used == sizeof out, "an answer that just fits");
  close(output);
}

int main(void) {
  check("a child that ends", 0, 0);
  check("a child that hangs with its output open", 0, 1);
  check("a child that closes its output and hangs", 1, 1);
  check_full_buffer();
  printf(failures ? "child_output_test: %d failed\n" : "child_output_test: ok\n", failures);
  return failures != 0;
}
