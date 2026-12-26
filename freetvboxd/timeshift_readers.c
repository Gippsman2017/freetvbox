#include <pthread.h>
#include <sys/socket.h>
#include "timeshift_readers.h"

#define READER_LIMIT 8

static int readers[READER_LIMIT];
static int reader_count;
static pthread_mutex_t readers_lock = PTHREAD_MUTEX_INITIALIZER;

int timeshift_readers_add(int client) {
  pthread_mutex_lock(&readers_lock);
  const int full = reader_count == READER_LIMIT;
  if (!full) readers[reader_count++] = client;
  pthread_mutex_unlock(&readers_lock);
  return full;
}

void timeshift_readers_remove(int client) {
  pthread_mutex_lock(&readers_lock);
  for (int i = 0; i < reader_count; i++) {
    if (readers[i] != client) continue;
    readers[i] = readers[--reader_count];
    break;
  }
  pthread_mutex_unlock(&readers_lock);
}

void timeshift_readers_cut(void) {
  pthread_mutex_lock(&readers_lock);
  for (int i = 0; i < reader_count; i++) shutdown(readers[i], SHUT_RDWR);
  pthread_mutex_unlock(&readers_lock);
}
