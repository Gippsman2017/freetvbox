#include <string.h>
#include "ed25519.h"

typedef int64_t field[16];

struct sha512 {
  uint64_t state[8];
  uint64_t length;
  uint8_t block[128];
  size_t used;
};

static const field field_zero;
static const field field_one = {1};
static const field curve_d = {
  0x78a3, 0x1359, 0x4dca, 0x75eb, 0xd8ab, 0x4141, 0x0a4d, 0x0070,
  0xe898, 0x7779, 0x4079, 0x8cc7, 0xfe73, 0x2b6f, 0x6cee, 0x5203,
};
static const field curve_d2 = {
  0xf159, 0x26b2, 0x9b94, 0xebd6, 0xb156, 0x8283, 0x149a, 0x00e0,
  0xd130, 0xeef3, 0x80f2, 0x198e, 0xfce7, 0x56df, 0xd9dc, 0x2406,
};
static const field base_x = {
  0xd51a, 0x8f25, 0x2d60, 0xc956, 0xa7b2, 0x9525, 0xc760, 0x692c,
  0xdc5c, 0xfdd6, 0xe231, 0xc0a4, 0x53fe, 0xcd6e, 0x36d3, 0x2169,
};
static const field base_y = {
  0x6658, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666,
  0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666, 0x6666,
};
static const field square_root_minus_one = {
  0xa0b0, 0x4a0e, 0x1b27, 0xc4ee, 0xe478, 0xad2f, 0x1806, 0x2f43,
  0xd7a7, 0x3dfb, 0x0099, 0x2b4d, 0xdf0b, 0x4fc1, 0x2480, 0x2b83,
};
static const int64_t group_order[32] = {
  0xed, 0xd3, 0xf5, 0x5c, 0x1a, 0x63, 0x12, 0x58, 0xd6, 0x9c, 0xf7, 0xa2, 0xde, 0xf9, 0xde, 0x14,
  0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x10,
};
static const uint64_t sha512_constants[80] = {
  0x428a2f98d728ae22ULL, 0x7137449123ef65cdULL, 0xb5c0fbcfec4d3b2fULL,
  0xe9b5dba58189dbbcULL, 0x3956c25bf348b538ULL, 0x59f111f1b605d019ULL,
  0x923f82a4af194f9bULL, 0xab1c5ed5da6d8118ULL, 0xd807aa98a3030242ULL,
  0x12835b0145706fbeULL, 0x243185be4ee4b28cULL, 0x550c7dc3d5ffb4e2ULL,
  0x72be5d74f27b896fULL, 0x80deb1fe3b1696b1ULL, 0x9bdc06a725c71235ULL,
  0xc19bf174cf692694ULL, 0xe49b69c19ef14ad2ULL, 0xefbe4786384f25e3ULL,
  0x0fc19dc68b8cd5b5ULL, 0x240ca1cc77ac9c65ULL, 0x2de92c6f592b0275ULL,
  0x4a7484aa6ea6e483ULL, 0x5cb0a9dcbd41fbd4ULL, 0x76f988da831153b5ULL,
  0x983e5152ee66dfabULL, 0xa831c66d2db43210ULL, 0xb00327c898fb213fULL,
  0xbf597fc7beef0ee4ULL, 0xc6e00bf33da88fc2ULL, 0xd5a79147930aa725ULL,
  0x06ca6351e003826fULL, 0x142929670a0e6e70ULL, 0x27b70a8546d22ffcULL,
  0x2e1b21385c26c926ULL, 0x4d2c6dfc5ac42aedULL, 0x53380d139d95b3dfULL,
  0x650a73548baf63deULL, 0x766a0abb3c77b2a8ULL, 0x81c2c92e47edaee6ULL,
  0x92722c851482353bULL, 0xa2bfe8a14cf10364ULL, 0xa81a664bbc423001ULL,
  0xc24b8b70d0f89791ULL, 0xc76c51a30654be30ULL, 0xd192e819d6ef5218ULL,
  0xd69906245565a910ULL, 0xf40e35855771202aULL, 0x106aa07032bbd1b8ULL,
  0x19a4c116b8d2d0c8ULL, 0x1e376c085141ab53ULL, 0x2748774cdf8eeb99ULL,
  0x34b0bcb5e19b48a8ULL, 0x391c0cb3c5c95a63ULL, 0x4ed8aa4ae3418acbULL,
  0x5b9cca4f7763e373ULL, 0x682e6ff3d6b2b8a3ULL, 0x748f82ee5defb2fcULL,
  0x78a5636f43172f60ULL, 0x84c87814a1f0ab72ULL, 0x8cc702081a6439ecULL,
  0x90befffa23631e28ULL, 0xa4506cebde82bde9ULL, 0xbef9a3f7b2c67915ULL,
  0xc67178f2e372532bULL, 0xca273eceea26619cULL, 0xd186b8c721c0c207ULL,
  0xeada7dd6cde0eb1eULL, 0xf57d4f7fee6ed178ULL, 0x06f067aa72176fbaULL,
  0x0a637dc5a2c898a6ULL, 0x113f9804bef90daeULL, 0x1b710b35131c471bULL,
  0x28db77f523047d84ULL, 0x32caab7b40c72493ULL, 0x3c9ebe0a15c9bebcULL,
  0x431d67c49c100d4cULL, 0x4cc5d4becb3e42b6ULL, 0x597f299cfc657e2aULL,
  0x5fcb6fab3ad6faecULL, 0x6c44198c4a475817ULL,
};
static const uint64_t sha512_initial_state[8] = {
  0x6a09e667f3bcc908ULL, 0xbb67ae8584caa73bULL, 0x3c6ef372fe94f82bULL, 0xa54ff53a5f1d36f1ULL,
  0x510e527fade682d1ULL, 0x9b05688c2b3e6c1fULL, 0x1f83d9abfb41bd6bULL, 0x5be0cd19137e2179ULL,
};

static void sha512_start(struct sha512 *hash);
static void sha512_add(struct sha512 *hash, const void *data, size_t size);
static void sha512_finish(struct sha512 *hash, uint8_t digest[64]);
static void sha512_compress(uint64_t state[8], const uint8_t block[128]);
static uint64_t rotate_right(uint64_t value, int bits);
static void copy_field(field out, const field in);
static void carry(field value);
static void swap_if(field p, field q, int swap);
static void pack_field(uint8_t out[32], const field value);
static int fields_differ(const field a, const field b);
static int parity(const field value);
static void unpack_field(field out, const uint8_t in[32]);
static void add_fields(field out, const field a, const field b);
static void subtract_fields(field out, const field a, const field b);
static void multiply_fields(field out, const field a, const field b);
static void square_field(field out, const field a);
static void invert_field(field out, const field in);
static void power_2_252_minus_3(field out, const field in);
static void add_points(field p[4], field q[4]);
static void swap_points_if(field p[4], field q[4], int swap);
static void pack_point(uint8_t out[32], field p[4]);
static void scalar_multiply(field p[4], field q[4], const uint8_t scalar[32]);
static void scalar_multiply_base(field p[4], const uint8_t scalar[32]);
static int unpack_negated_point(field out[4], const uint8_t packed[32]);
static void reduce_modulo_order(uint8_t out[32], int64_t wide[64]);
static void reduce_hash(uint8_t hash[64]);
static int bytes_differ(const uint8_t *a, const uint8_t *b, size_t size);

int ed25519_verify(const uint8_t signature[ED25519_SIGNATURE_BYTES], const void *message,
  size_t size, const uint8_t public_key[ED25519_PUBLIC_KEY_BYTES]) {
  field negated_key[4];
  if (unpack_negated_point(negated_key, public_key)) return -1;
  struct sha512 hash;
  uint8_t digest[64];
  sha512_start(&hash);
  sha512_add(&hash, signature, 32);
  sha512_add(&hash, public_key, ED25519_PUBLIC_KEY_BYTES);
  sha512_add(&hash, message, size);
  sha512_finish(&hash, digest);
  reduce_hash(digest);
  field sum[4];
  field base_part[4];
  scalar_multiply(sum, negated_key, digest);
  scalar_multiply_base(base_part, signature + 32);
  add_points(sum, base_part);
  uint8_t expected[32];
  pack_point(expected, sum);
  return bytes_differ(signature, expected, 32) ? -1 : 0;
}

static void sha512_start(struct sha512 *hash) {
  memcpy(hash->state, sha512_initial_state, sizeof sha512_initial_state);
  hash->length = 0;
  hash->used = 0;
}

static void sha512_add(struct sha512 *hash, const void *data, size_t size) {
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
    sha512_compress(hash->state, hash->block);
    hash->used = 0;
  }
}

static void sha512_finish(struct sha512 *hash, uint8_t digest[64]) {
  const uint64_t bits = hash->length * 8;
  const uint8_t marker = 0x80;
  const uint8_t zero = 0;
  sha512_add(hash, &marker, 1);
  while (hash->used != 112) sha512_add(hash, &zero, 1);
  uint8_t length[16] = {0};
  for (int i = 0; i < 8; i++) length[8 + i] = (uint8_t)(bits >> (56 - 8 * i));
  sha512_add(hash, length, sizeof length);
  for (int i = 0; i < 8; i++) {
    for (int j = 0; j < 8; j++) digest[8 * i + j] = (uint8_t)(hash->state[i] >> (56 - 8 * j));
  }
}

static void sha512_compress(uint64_t state[8], const uint8_t block[128]) {
  uint64_t schedule[80];
  for (int i = 0; i < 16; i++) {
    schedule[i] = 0;
    for (int j = 0; j < 8; j++) schedule[i] = schedule[i] << 8 | block[8 * i + j];
  }
  for (int i = 16; i < 80; i++) {
    const uint64_t a = schedule[i - 15];
    const uint64_t b = schedule[i - 2];
    const uint64_t small0 = rotate_right(a, 1) ^ rotate_right(a, 8) ^ (a >> 7);
    const uint64_t small1 = rotate_right(b, 19) ^ rotate_right(b, 61) ^ (b >> 6);
    schedule[i] = schedule[i - 16] + small0 + schedule[i - 7] + small1;
  }
  uint64_t v[8];
  memcpy(v, state, sizeof v);
  for (int i = 0; i < 80; i++) {
    const uint64_t big1 = rotate_right(v[4], 14) ^ rotate_right(v[4], 18) ^ rotate_right(v[4], 41);
    const uint64_t choose = (v[4] & v[5]) ^ (~v[4] & v[6]);
    const uint64_t first = v[7] + big1 + choose + sha512_constants[i] + schedule[i];
    const uint64_t big0 = rotate_right(v[0], 28) ^ rotate_right(v[0], 34) ^ rotate_right(v[0], 39);
    const uint64_t majority = (v[0] & v[1]) ^ (v[0] & v[2]) ^ (v[1] & v[2]);
    memmove(v + 1, v, 7 * sizeof v[0]);
    v[4] += first;
    v[0] = first + big0 + majority;
  }
  for (int i = 0; i < 8; i++) state[i] += v[i];
}

static uint64_t rotate_right(uint64_t value, int bits) {
  return (value >> bits) | (value << (64 - bits));
}

static void copy_field(field out, const field in) {
  for (int i = 0; i < 16; i++) out[i] = in[i];
}

static void carry(field value) {
  for (int i = 0; i < 16; i++) {
    value[i] += (int64_t)1 << 16;
    const int64_t overflow = value[i] >> 16;
    if (i < 15) value[i + 1] += overflow - 1;
    else value[0] += 38 * (overflow - 1);
    value[i] -= overflow * 65536;
  }
}

static void swap_if(field p, field q, int swap) {
  const int64_t mask = ~((int64_t)swap - 1);
  for (int i = 0; i < 16; i++) {
    const int64_t difference = mask & (p[i] ^ q[i]);
    p[i] ^= difference;
    q[i] ^= difference;
  }
}

static void pack_field(uint8_t out[32], const field value) {
  field t;
  field m;
  copy_field(t, value);
  carry(t);
  carry(t);
  carry(t);
  for (int pass = 0; pass < 2; pass++) {
    m[0] = t[0] - 0xffed;
    for (int i = 1; i < 15; i++) {
      m[i] = t[i] - 0xffff - ((m[i - 1] >> 16) & 1);
      m[i - 1] &= 0xffff;
    }
    m[15] = t[15] - 0x7fff - ((m[14] >> 16) & 1);
    const int borrow = (int)((m[15] >> 16) & 1);
    m[14] &= 0xffff;
    swap_if(t, m, 1 - borrow);
  }
  for (int i = 0; i < 16; i++) {
    out[2 * i] = (uint8_t)(t[i] & 0xff);
    out[2 * i + 1] = (uint8_t)(t[i] >> 8);
  }
}

static int fields_differ(const field a, const field b) {
  uint8_t packed_a[32];
  uint8_t packed_b[32];
  pack_field(packed_a, a);
  pack_field(packed_b, b);
  return bytes_differ(packed_a, packed_b, 32);
}

static int parity(const field value) {
  uint8_t packed[32];
  pack_field(packed, value);
  return packed[0] & 1;
}

static void unpack_field(field out, const uint8_t in[32]) {
  for (int i = 0; i < 16; i++) out[i] = in[2 * i] + ((int64_t)in[2 * i + 1] << 8);
  out[15] &= 0x7fff;
}

static void add_fields(field out, const field a, const field b) {
  for (int i = 0; i < 16; i++) out[i] = a[i] + b[i];
}

static void subtract_fields(field out, const field a, const field b) {
  for (int i = 0; i < 16; i++) out[i] = a[i] - b[i];
}

static void multiply_fields(field out, const field a, const field b) {
  int64_t product[31] = {0};
  for (int i = 0; i < 16; i++) {
    for (int j = 0; j < 16; j++) product[i + j] += a[i] * b[j];
  }
  for (int i = 0; i < 15; i++) product[i] += 38 * product[i + 16];
  for (int i = 0; i < 16; i++) out[i] = product[i];
  carry(out);
  carry(out);
}

static void square_field(field out, const field a) {
  multiply_fields(out, a, a);
}

static void invert_field(field out, const field in) {
  field c;
  copy_field(c, in);
  for (int bit = 253; bit >= 0; bit--) {
    square_field(c, c);
    if (bit != 2 && bit != 4) multiply_fields(c, c, in);
  }
  copy_field(out, c);
}

static void power_2_252_minus_3(field out, const field in) {
  field c;
  copy_field(c, in);
  for (int bit = 250; bit >= 0; bit--) {
    square_field(c, c);
    if (bit != 1) multiply_fields(c, c, in);
  }
  copy_field(out, c);
}

static void add_points(field p[4], field q[4]) {
  field a, b, c, d, t, e, f, g, h;
  subtract_fields(a, p[1], p[0]);
  subtract_fields(t, q[1], q[0]);
  multiply_fields(a, a, t);
  add_fields(b, p[0], p[1]);
  add_fields(t, q[0], q[1]);
  multiply_fields(b, b, t);
  multiply_fields(c, p[3], q[3]);
  multiply_fields(c, c, curve_d2);
  multiply_fields(d, p[2], q[2]);
  add_fields(d, d, d);
  subtract_fields(e, b, a);
  subtract_fields(f, d, c);
  add_fields(g, d, c);
  add_fields(h, b, a);
  multiply_fields(p[0], e, f);
  multiply_fields(p[1], h, g);
  multiply_fields(p[2], g, f);
  multiply_fields(p[3], e, h);
}

static void swap_points_if(field p[4], field q[4], int swap) {
  for (int i = 0; i < 4; i++) swap_if(p[i], q[i], swap);
}

static void pack_point(uint8_t out[32], field p[4]) {
  field inverse_z, x, y;
  invert_field(inverse_z, p[2]);
  multiply_fields(x, p[0], inverse_z);
  multiply_fields(y, p[1], inverse_z);
  pack_field(out, y);
  out[31] ^= (uint8_t)(parity(x) << 7);
}

static void scalar_multiply(field p[4], field q[4], const uint8_t scalar[32]) {
  copy_field(p[0], field_zero);
  copy_field(p[1], field_one);
  copy_field(p[2], field_one);
  copy_field(p[3], field_zero);
  for (int i = 255; i >= 0; i--) {
    const int bit = (scalar[i / 8] >> (i & 7)) & 1;
    swap_points_if(p, q, bit);
    add_points(q, p);
    add_points(p, p);
    swap_points_if(p, q, bit);
  }
}

static void scalar_multiply_base(field p[4], const uint8_t scalar[32]) {
  field q[4];
  copy_field(q[0], base_x);
  copy_field(q[1], base_y);
  copy_field(q[2], field_one);
  multiply_fields(q[3], base_x, base_y);
  scalar_multiply(p, q, scalar);
}

static int unpack_negated_point(field out[4], const uint8_t packed[32]) {
  field t, check, numerator, denominator, denominator2, denominator4, denominator6;
  copy_field(out[2], field_one);
  unpack_field(out[1], packed);
  square_field(numerator, out[1]);
  multiply_fields(denominator, numerator, curve_d);
  subtract_fields(numerator, numerator, out[2]);
  add_fields(denominator, out[2], denominator);
  square_field(denominator2, denominator);
  square_field(denominator4, denominator2);
  multiply_fields(denominator6, denominator4, denominator2);
  multiply_fields(t, denominator6, numerator);
  multiply_fields(t, t, denominator);
  power_2_252_minus_3(t, t);
  multiply_fields(t, t, numerator);
  multiply_fields(t, t, denominator);
  multiply_fields(t, t, denominator);
  multiply_fields(out[0], t, denominator);
  square_field(check, out[0]);
  multiply_fields(check, check, denominator);
  if (fields_differ(check, numerator)) multiply_fields(out[0], out[0], square_root_minus_one);
  square_field(check, out[0]);
  multiply_fields(check, check, denominator);
  if (fields_differ(check, numerator)) return -1;
  if (parity(out[0]) == (packed[31] >> 7)) subtract_fields(out[0], field_zero, out[0]);
  multiply_fields(out[3], out[0], out[1]);
  return 0;
}

static void reduce_modulo_order(uint8_t out[32], int64_t wide[64]) {
  for (int i = 63; i >= 32; i--) {
    int64_t overflow = 0;
    int j;
    for (j = i - 32; j < i - 12; j++) {
      wide[j] += overflow - 16 * wide[i] * group_order[j - (i - 32)];
      overflow = (wide[j] + 128) >> 8;
      wide[j] -= overflow * 256;
    }
    wide[j] += overflow;
    wide[i] = 0;
  }
  int64_t overflow = 0;
  for (int j = 0; j < 32; j++) {
    wide[j] += overflow - (wide[31] >> 4) * group_order[j];
    overflow = wide[j] >> 8;
    wide[j] &= 255;
  }
  for (int j = 0; j < 32; j++) wide[j] -= overflow * group_order[j];
  for (int i = 0; i < 32; i++) {
    wide[i + 1] += wide[i] >> 8;
    out[i] = (uint8_t)(wide[i] & 255);
  }
}

static void reduce_hash(uint8_t hash[64]) {
  int64_t wide[64];
  for (int i = 0; i < 64; i++) wide[i] = hash[i];
  memset(hash, 0, 64);
  reduce_modulo_order(hash, wide);
}

static int bytes_differ(const uint8_t *a, const uint8_t *b, size_t size) {
  uint8_t difference = 0;
  for (size_t i = 0; i < size; i++) difference |= a[i] ^ b[i];
  return difference != 0;
}
