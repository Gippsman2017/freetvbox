#include <stdint.h>
#include <stdio.h>
#include <unistd.h>
#include "ui_assert.h"

#define STACK_WORDS_SCANNED 1024
#define REPORT_PAUSE_SECONDS 60

#ifdef __linux__
extern char __executable_start[];
extern char etext[];

static int in_program_text(uintptr_t value) {
  return value >= (uintptr_t)__executable_start && value < (uintptr_t)etext;
}
#else
static int in_program_text(uintptr_t value) {
  (void)value;
  return 0;
}
#endif

void ui_assert_failed(void) {
  volatile uintptr_t marker = 0;
  const volatile uintptr_t *stack = &marker;
  printf("FREETVBOXD LVGL_ASSERT CALLER=%p\n", __builtin_return_address(0));
  for (int i = 0; i < STACK_WORDS_SCANNED; i++) {
    if (in_program_text(stack[i])) printf("FREETVBOXD LVGL_ASSERT STACK=%d TEXT=%p\n", i, (void *)stack[i]);
  }
  fflush(stdout);
  for (;;) sleep(REPORT_PAUSE_SECONDS);
}
