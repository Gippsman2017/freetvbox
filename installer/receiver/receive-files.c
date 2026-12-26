#include <stddef.h>
#include <stdint.h>

enum { SYS_EXIT = 1, SYS_READ = 3, SYS_WRITE = 4, SYS_OPEN = 5, SYS_CLOSE = 6, SYS_UNLINK = 10, SYS_GETPID = 20,
       SYS_RENAME = 38, SYS_IOCTL = 54, SYS_FCHMOD = 94, SYS_FSYNC = 118, SYS_POLL = 168,
       SYS_SIGACTION = 174, SYS_CLOCK = 263 };
enum { OPEN_NEW_FILE = 01 | 0100 | 0200 | 0100000 };
enum { INTERRUPTED = -4, DISK_FULL = -28, QUOTA_FULL = -122 };
enum { ENDED = 0, STALLED = -1 };
enum { ESCAPE = 0x7d, ESCAPE_FLIP = 0x20 };
enum { HANG_UP = 1, BROKEN_PIPE = 13, IGNORE = 1 };
enum { STALL_MS = 20000, LIFE_MS = 1800000, REPORT_MS = 100 };
enum { INPUT_BYTES = 65536, HEADER_BYTES = 512, PATH_BYTES = 400, PART_ENDING_BYTES = 20 };

struct poll_entry { int fd; short events, seen; };
struct clock { long seconds, nanoseconds; };
struct signal_action { unsigned long handler, flags, restorer, mask[2]; };
struct terminal { uint32_t input, output, control, local; uint8_t line, keys[19]; };
struct sha256 { uint32_t state[8]; uint64_t bytes; uint8_t block[64]; };
struct header { uint32_t mode, bytes; char sum[65], path[PATH_BYTES], partial[PATH_BYTES + PART_ENDING_BYTES]; };

static uint8_t input[INPUT_BYTES], decoded[INPUT_BYTES];
static size_t input_at, input_end;
static int escaped;
static const char *partial_file;
static uint32_t own_pid, started_ms, reported_ms, total_bytes, files_placed;

static long call(long number, long a, long b, long c) {
  register long r0 __asm__("r0") = a;
  register long r1 __asm__("r1") = b;
  register long r2 __asm__("r2") = c;
  register long r3 __asm__("r3") = number == SYS_SIGACTION ? 8 : 0;
  register long r7 __asm__("r7") = number;
  __asm__ volatile("svc 0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r3), "r"(r7) : "memory");
  return r0;
}

void *memcpy(void *to, const void *from, size_t bytes) {
  uint8_t *out = to;
  const uint8_t *in = from;
  while (bytes--) *out++ = *in++;
  return to;
}

void *memset(void *to, int value, size_t bytes) {
  uint8_t *out = to;
  while (bytes--) *out++ = (uint8_t)value;
  return to;
}

static uint32_t now_ms(void) {
  struct clock now;
  call(SYS_CLOCK, 1, (long)&now, 0);
  return (uint32_t)now.seconds * 1000u + (uint32_t)now.nanoseconds / 1000000u;
}

static size_t write_number(char *out, uint32_t number) {
  char digits[10];
  size_t count = 0, at = 0;
  do digits[count++] = (char)('0' + number % 10);
  while (number /= 10);
  while (count) out[at++] = digits[--count];
  return at;
}

static void say(const char *word, uint32_t number) {
  char line[48];
  size_t at = 0;
  while (*word) line[at++] = *word++;
  line[at++] = ' ';
  at += write_number(line + at, number);
  line[at++] = '\n';
  call(SYS_WRITE, 1, (long)line, (long)at);
}

static long wait_and_read(void) {
  struct poll_entry entry = {0, 1, 0};
  long got;
  do got = call(SYS_POLL, (long)&entry, 1, STALL_MS);
  while (got == INTERRUPTED);
  if (got <= 0) return STALLED;
  do got = call(SYS_READ, 0, (long)input, INPUT_BYTES);
  while (got == INTERRUPTED);
  return got > 0 ? got : ENDED;
}

static int out_of_time(void) { return now_ms() - started_ms > LIFE_MS; }

static void __attribute__((noreturn)) stop(const char *reason, long number) {
  if (partial_file) call(SYS_UNLINK, (long)partial_file, 0, 0);
  say(reason, (uint32_t)(number < 0 ? -number : number));
  for (;;) call(SYS_EXIT, 1, 0, 0);
}

static void __attribute__((noreturn)) refuse(const char *reason, long number) {
  if (partial_file) call(SYS_UNLINK, (long)partial_file, 0, 0);
  partial_file = NULL;
  say(reason, (uint32_t)(number < 0 ? -number : number));
  while (!out_of_time() && wait_and_read() > 0);
  for (;;) call(SYS_EXIT, 1, 0, 0);
}

static void __attribute__((noreturn)) stop_writing(long error) {
  refuse(error == DISK_FULL || error == QUOTA_FULL ? "NO full" : "NO write", error);
}

static void read_input(void) {
  long got = out_of_time() ? STALLED : wait_and_read();
  if (got <= 0) stop(got == ENDED ? "NO end" : "NO stall", 0);
  input_at = 0;
  input_end = (size_t)got;
}

static size_t take(uint8_t *out, size_t wanted) {
  size_t taken = 0;
  if (input_at == input_end) read_input();
  while (taken < wanted && input_at < input_end) {
    uint8_t byte = input[input_at++];
    if (escaped) {
      byte ^= ESCAPE_FLIP;
      escaped = 0;
    } else if (byte == ESCAPE) {
      escaped = 1;
      continue;
    }
    out[taken++] = byte;
  }
  return taken;
}

static uint32_t rotate(uint32_t value, int by) { return value >> by | value << (32 - by); }

static void sha256_block(struct sha256 *sum, const uint8_t *block) {
  static const uint32_t constants[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};
  uint32_t words[64], s[8];
  int i;
  for (i = 0; i < 16; i++) words[i] = (uint32_t)block[i * 4] << 24 | (uint32_t)block[i * 4 + 1] << 16 |
    (uint32_t)block[i * 4 + 2] << 8 | block[i * 4 + 3];
  for (; i < 64; i++) {
    uint32_t a = words[i - 15], b = words[i - 2];
    words[i] = words[i - 16] + (rotate(a, 7) ^ rotate(a, 18) ^ a >> 3) + words[i - 7] +
      (rotate(b, 17) ^ rotate(b, 19) ^ b >> 10);
  }
  for (i = 0; i < 8; i++) s[i] = sum->state[i];
  for (i = 0; i < 64; i++) {
    uint32_t first = s[7] + (rotate(s[4], 6) ^ rotate(s[4], 11) ^ rotate(s[4], 25)) +
      ((s[4] & s[5]) ^ (~s[4] & s[6])) + constants[i] + words[i];
    uint32_t second = (rotate(s[0], 2) ^ rotate(s[0], 13) ^ rotate(s[0], 22)) +
      ((s[0] & s[1]) ^ (s[0] & s[2]) ^ (s[1] & s[2]));
    s[7] = s[6]; s[6] = s[5]; s[5] = s[4]; s[4] = s[3] + first;
    s[3] = s[2]; s[2] = s[1]; s[1] = s[0]; s[0] = first + second;
  }
  for (i = 0; i < 8; i++) sum->state[i] += s[i];
}

static void sha256_start(struct sha256 *sum) {
  static const uint32_t first[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
    0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
  memcpy(sum->state, first, sizeof(first));
  sum->bytes = 0;
}

static void sha256_add(struct sha256 *sum, const uint8_t *data, size_t bytes) {
  size_t held = (size_t)(sum->bytes & 63);
  sum->bytes += bytes;
  while (bytes) {
    size_t part = 64 - held < bytes ? 64 - held : bytes;
    if (part == 64) sha256_block(sum, data);
    else {
      memcpy(sum->block + held, data, part);
      if (held + part == 64) sha256_block(sum, sum->block);
    }
    held = (held + part) & 63;
    data += part;
    bytes -= part;
  }
}

static int sha256_matches(struct sha256 *sum, const char *wanted) {
  static const char hex[] = "0123456789abcdef";
  uint64_t bits = sum->bytes * 8;
  uint8_t ending[72] = {0x80};
  size_t padding = 64 - (size_t)((sum->bytes + 8) & 63);
  for (int i = 0; i < 8; i++) ending[padding + (size_t)i] = (uint8_t)(bits >> (56 - i * 8));
  sha256_add(sum, ending, padding + 8);
  for (int i = 0; i < 64; i++) {
    if (wanted[i] != hex[sum->state[i / 8] >> (28 - i % 8 * 4) & 15]) return 0;
  }
  return 1;
}

static const char *read_number(const char *text, uint32_t base, uint32_t *number) {
  *number = 0;
  while (*text >= '0' && *text < (char)('0' + base)) *number = *number * base + (uint32_t)(*text++ - '0');
  if (*text != ' ') refuse("NO header", 0);
  return text + 1;
}

static int read_header(struct header *header) {
  static char line[HEADER_BYTES];
  const char *text = line;
  size_t at = 0, i;
  for (;;) {
    if (at == sizeof(line)) refuse("NO header", 0);
    if (!take((uint8_t *)line + at, 1)) continue;
    if (line[at] == '\n') break;
    at++;
  }
  line[at] = 0;
  if (at == 3 && line[0] == 'E' && line[1] == 'N' && line[2] == 'D') return 0;
  text = read_number(text, 8, &header->mode);
  text = read_number(text, 10, &header->bytes);
  for (i = 0; i < 64; i++) {
    if (!text[i]) refuse("NO header", 0);
    header->sum[i] = text[i];
  }
  if (text[64] != ' ' || text[65] != '/') refuse("NO header", 0);
  text += 65;
  for (i = 0; text[i]; i++) {
    if (i == PATH_BYTES - 1) refuse("NO header", 0);
    header->path[i] = header->partial[i] = text[i];
  }
  header->path[i] = 0;
  header->partial[i++] = '.';
  i += write_number(header->partial + i, own_pid);
  memcpy(header->partial + i, ".part", 6);
  return 1;
}

static void write_all(int file, const uint8_t *data, size_t bytes) {
  while (bytes) {
    long written = call(SYS_WRITE, file, (long)data, (long)bytes);
    if (written == INTERRUPTED) continue;
    if (written <= 0) stop_writing(written);
    data += written;
    bytes -= (size_t)written;
  }
}

static void report_bytes(void) {
  uint32_t now = now_ms();
  if (now - reported_ms < REPORT_MS) return;
  reported_ms = now;
  say("AT", total_bytes);
}

static size_t fill(uint32_t left) {
  size_t wanted = left < sizeof(decoded) ? left : sizeof(decoded);
  size_t held = 0;
  while (held < wanted) {
    size_t taken = take(decoded + held, wanted - held);
    held += taken;
    total_bytes += taken;
    report_bytes();
  }
  return held;
}

static void receive_file(const struct header *header) {
  struct sha256 sum;
  uint32_t left = header->bytes;
  long result;
  int file;
  call(SYS_UNLINK, (long)header->partial, 0, 0);
  file = (int)call(SYS_OPEN, (long)header->partial, OPEN_NEW_FILE, 0600);
  if (file < 0) stop_writing(file);
  partial_file = header->partial;
  sha256_start(&sum);
  while (left) {
    size_t held = fill(left);
    sha256_add(&sum, decoded, held);
    write_all(file, decoded, held);
    left -= held;
  }
  say("AT", total_bytes);
  if (!sha256_matches(&sum, header->sum)) refuse("NO sum", 0);
  if ((result = call(SYS_FCHMOD, file, (long)header->mode, 0)) < 0) stop_writing(result);
  if ((result = call(SYS_FSYNC, file, 0, 0)) < 0) stop_writing(result);
  call(SYS_CLOSE, file, 0, 0);
  result = call(SYS_RENAME, (long)header->partial, (long)header->path, 0);
  if (result < 0) stop_writing(result);
  partial_file = NULL;
  say("OK", ++files_placed);
}

static void ignore_signal(int number) {
  struct signal_action action = {IGNORE, 0, 0, {0, 0}};
  call(SYS_SIGACTION, number, (long)&action, 0);
}

static void make_terminal_raw(void) {
  struct terminal terminal;
  if (call(SYS_IOCTL, 0, 0x5401, (long)&terminal) < 0) return;
  terminal.input = terminal.output = terminal.local = 0;
  terminal.control = (terminal.control & ~0000460u) | 0000060u;
  terminal.keys[5] = 0;
  terminal.keys[6] = 1;
  call(SYS_IOCTL, 0, 0x5402, (long)&terminal);
}

static void __attribute__((noreturn, used)) receive(long *stack) {
  static struct header header;
  const char *own_file = (const char *)stack[1];
  call(SYS_UNLINK, (long)own_file, 0, 0);
  ignore_signal(HANG_UP);
  ignore_signal(BROKEN_PIPE);
  make_terminal_raw();
  started_ms = now_ms();
  own_pid = (uint32_t)call(SYS_GETPID, 0, 0, 0);
  say("READY", own_pid);
  while (read_header(&header)) receive_file(&header);
  say("BYE", files_placed);
  for (;;) call(SYS_EXIT, 0, 0, 0);
}

void __attribute__((naked, noreturn)) _start(void) {
  __asm__ volatile("mov r0, sp\n\tb receive");
}
