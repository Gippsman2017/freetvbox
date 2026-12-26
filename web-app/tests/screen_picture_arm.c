#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../screen_picture.h"

#define BMP_LIMIT (8 * 1024 * 1024)
#define THREAD_STACK (256 * 1024)
#define ROUNDS 20

struct job {
  uint8_t *bmp;
  size_t bmp_size;
  uint8_t *jpeg;
  size_t jpeg_size;
};

static void *encode(void *argument) {
  struct job *job = argument;
  job->jpeg_size = screen_picture_jpeg(job->bmp, job->bmp_size, job->jpeg, SCREEN_PICTURE_BYTES);
  return NULL;
}

static long resident_kilobytes(void) {
  long pages = 0;
  long resident = 0;
  FILE *file = fopen("/proc/self/statm", "r");
  if (!file || fscanf(file, "%ld %ld", &pages, &resident) != 2) resident = 0;
  if (file) fclose(file);
  return resident * 4;
}

static void encode_in_small_thread(struct job *job) {
  pthread_attr_t attributes;
  pthread_t thread;
  pthread_attr_init(&attributes);
  pthread_attr_setstacksize(&attributes, THREAD_STACK);
  if (pthread_create(&thread, &attributes, encode, job)) exit(2);
  pthread_join(thread, NULL);
}

int main(int argc, char **argv) {
  struct job job = {malloc(BMP_LIMIT), 0, malloc(SCREEN_PICTURE_BYTES), 0};
  FILE *file = argc == 3 ? fopen(argv[1], "rb") : NULL;
  if (!file) return 2;
  job.bmp_size = fread(job.bmp, 1, BMP_LIMIT, file);
  fclose(file);
  encode_in_small_thread(&job);
  const long first = resident_kilobytes();
  for (int i = 1; i < ROUNDS; i++) encode_in_small_thread(&job);
  printf("SCREEN PICTURE BYTES=%zu RSS_FIRST_KB=%ld RSS_LAST_KB=%ld\n", job.jpeg_size, first,
    resident_kilobytes());
  FILE *out = fopen(argv[2], "wb");
  if (!out) return 2;
  fwrite(job.jpeg, 1, job.jpeg_size, out);
  fclose(out);
  const size_t kept = job.jpeg_size;
  job.bmp_size -= 1;
  encode_in_small_thread(&job);
  return !kept || job.jpeg_size;
}
