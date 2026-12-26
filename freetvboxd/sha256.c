#include <stdio.h>
#include <string.h>
#include "sha256.h"

static const uint32_t round_constants[64] = {
  0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U,
  0x923f82a4U, 0xab1c5ed5U, 0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U,
  0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U, 0xe49b69c1U, 0xefbe4786U,
  0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
  0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U,
  0x06ca6351U, 0x14292967U, 0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U,
  0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U, 0xa2bfe8a1U, 0xa81a664bU,
  0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
  0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU,
  0x5b9cca4fU, 0x682e6ff3U, 0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U,
  0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U,
};

static const uint32_t initial_state[8] = {
  0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU, 0x510e527fU, 0x9b05688cU, 0x1f83d9abU,
  0x5be0cd19U,
};

static void compress(uint32_t state[8], const uint8_t block[64]);
static uint32_t rotate_right(uint32_t value, int bits);
static uint32_t read_big_endian(const uint8_t *bytes);

void sha256_start(struct sha256 *hash) {
  memcpy(hash->state, initial_state, sizeof initial_state);
  hash->length = 0;
  hash->used = 0;
}

void sha256_add(struct sha256 *hash, const void *data, size_t size) {
  const uint8_t *bytes = data;
  hash->length += size;
  while (size) {
    size_t take = sizeof hash->block - hash->used;
    if (take > size) take = size;
    memcpy(hash->block + hash->used, bytes, take);
    hash->used += take;
    bytes += take;
    size -= take;
    if (hash->used < sizeof hash->block) return;
    compress(hash->state, hash->block);
    hash->used = 0;
  }
}

void sha256_finish(struct sha256 *hash, uint8_t digest[SHA256_BYTES]) {
  const uint64_t bits = hash->length * 8;
  const uint8_t marker = 0x80;
  const uint8_t zero = 0;
  sha256_add(hash, &marker, 1);
  while (hash->used != 56) sha256_add(hash, &zero, 1);
  uint8_t length[8];
  for (int i = 0; i < 8; i++) length[i] = (uint8_t)(bits >> (56 - 8 * i));
  sha256_add(hash, length, sizeof length);
  for (int i = 0; i < 8; i++) {
    for (int j = 0; j < 4; j++) digest[4 * i + j] = (uint8_t)(hash->state[i] >> (24 - 8 * j));
  }
}

void sha256_hex(const uint8_t digest[SHA256_BYTES], char out[2 * SHA256_BYTES + 1]) {
  for (int i = 0; i < SHA256_BYTES; i++) snprintf(out + 2 * i, 3, "%02x", digest[i]);
}

int sha256_file_hex(const char *path, char out[2 * SHA256_BYTES + 1], long *bytes) {
  FILE *file = fopen(path, "rb");
  if (!file) return -1;
  struct sha256 hash;
  sha256_start(&hash);
  uint8_t buffer[16384];
  size_t got;
  long total = 0;
  while ((got = fread(buffer, 1, sizeof buffer, file)) > 0) {
    sha256_add(&hash, buffer, got);
    total += (long)got;
  }
  const int failed = ferror(file);
  fclose(file);
  if (failed) return -1;
  uint8_t digest[SHA256_BYTES];
  sha256_finish(&hash, digest);
  sha256_hex(digest, out);
  if (bytes) *bytes = total;
  return 0;
}

static void compress(uint32_t state[8], const uint8_t block[64]) {
  uint32_t schedule[64];
  for (int i = 0; i < 16; i++) schedule[i] = read_big_endian(block + 4 * i);
  for (int i = 16; i < 64; i++) {
    const uint32_t a = schedule[i - 15];
    const uint32_t b = schedule[i - 2];
    const uint32_t small0 = rotate_right(a, 7) ^ rotate_right(a, 18) ^ (a >> 3);
    const uint32_t small1 = rotate_right(b, 17) ^ rotate_right(b, 19) ^ (b >> 10);
    schedule[i] = schedule[i - 16] + small0 + schedule[i - 7] + small1;
  }
  uint32_t v[8];
  memcpy(v, state, sizeof v);
  for (int i = 0; i < 64; i++) {
    const uint32_t big1 = rotate_right(v[4], 6) ^ rotate_right(v[4], 11) ^ rotate_right(v[4], 25);
    const uint32_t choose = (v[4] & v[5]) ^ (~v[4] & v[6]);
    const uint32_t first = v[7] + big1 + choose + round_constants[i] + schedule[i];
    const uint32_t big0 = rotate_right(v[0], 2) ^ rotate_right(v[0], 13) ^ rotate_right(v[0], 22);
    const uint32_t majority = (v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]);
    memmove(v + 1, v, 7 * sizeof v[0]);
    v[4] += first;
    v[0] = first + big0 + majority;
  }
  for (int i = 0; i < 8; i++) state[i] += v[i];
}

static uint32_t rotate_right(uint32_t value, int bits) {
  return (value >> bits) | (value << (32 - bits));
}

static uint32_t read_big_endian(const uint8_t *bytes) {
  return (uint32_t)bytes[0] << 24 | (uint32_t)bytes[1] << 16 | (uint32_t)bytes[2] << 8 | bytes[3];
}
