#define main unused_exfat_main
#include "fuse/main.c"
#undef main
#include <fuse_lowlevel.h>
#include <signal.h>
#include <sys/mount.h>
#include <sys/wait.h>
#include "confine.h"
#include "exfat_mount.h"

#define EXFAT_MEMORY_MB 128
#define EXFAT_READ_SECONDS 30
#define EXFAT_REQUEST_SECONDS 10
#define EXFAT_DEVICE "/dev/fuse"
#define EXFAT_TYPE "fuseblk.exfat"
#define EXFAT_FLAGS (MS_RDONLY | MS_NOSUID | MS_NODEV | MS_NOEXEC)
#define FOLDER_BITS 040000

struct mounter {
  pid_t child;
  int ask;
  int answer;
};

static int opened_device = -1;

int exfat_device_open(const char *path, int flags, ...);
struct fuse_chan *fuse_kern_chan_new(int file);
static int start_mounter(struct mounter *mounter, const char *device, const char *folder,
  int fuse_file);
static int wait_and_mount(const char *device, const char *folder, int fuse_file, int ask);
static int ask_for_mount(const struct mounter *mounter);
static struct fuse *files_on(int fuse_file);
static int read_disk(const char *root, const char *device);
static int serve(struct fuse *files);
static int count_once(const char *path, struct statvfs *space);

int exfat_mount_serve(const char *root, const char *device, const char *folder) {
  for (int file = 0; file <= STDERR_FILENO; file++) if (fcntl(file, F_GETFD) < 0) return -1;
  signal(SIGPIPE, SIG_IGN);
  opened_device = open(device, O_RDONLY | O_CLOEXEC);
  const int fuse_file = open(EXFAT_DEVICE, O_RDWR | O_CLOEXEC);
  struct mounter mounter;
  if (opened_device < 0 || fuse_file < 0) return -1;
  if (start_mounter(&mounter, device, folder, fuse_file)) return -1;
  struct fuse *files = files_on(fuse_file);
  if (!files || read_disk(root, device) || ask_for_mount(&mounter)) return -1;
  return serve(files);
}

int exfat_device_open(const char *path, int flags, ...) {
  (void)path;
  (void)flags;
  return opened_device;
}

static int start_mounter(struct mounter *mounter, const char *device, const char *folder,
  int fuse_file) {
  int ask[2];
  int answer[2];
  if (pipe(ask) || pipe(answer)) return -1;
  mounter->child = fork();
  if (mounter->child < 0) return -1;
  if (!mounter->child) {
    close(ask[1]);
    close(answer[0]);
    close(opened_device);
    const char mounted = (char)!wait_and_mount(device, folder, fuse_file, ask[0]);
    _exit(write(answer[1], &mounted, 1) != 1);
  }
  close(ask[0]);
  close(answer[1]);
  mounter->ask = ask[1];
  mounter->answer = answer[0];
  return 0;
}

static int wait_and_mount(const char *device, const char *folder, int fuse_file, int ask) {
  char ready = 0;
  if (read(ask, &ready, 1) != 1) return -1;
  char options[160];
  snprintf(options, sizeof options, "fd=%d,rootmode=%o,user_id=0,group_id=0,allow_other,"
    "default_permissions", fuse_file, FOLDER_BITS);
  return mount(device, folder, EXFAT_TYPE, EXFAT_FLAGS, options);
}

static int ask_for_mount(const struct mounter *mounter) {
  const char ready = 1;
  char mounted = 0;
  const int answered = write(mounter->ask, &ready, 1) == 1 &&
    read(mounter->answer, &mounted, 1) == 1;
  close(mounter->ask);
  close(mounter->answer);
  waitpid(mounter->child, NULL, 0);
  return answered && mounted ? 0 : -1;
}

static struct fuse *files_on(int fuse_file) {
  static struct fuse_operations reading;
  reading.getattr = fuse_exfat_getattr;
  reading.readdir = fuse_exfat_readdir;
  reading.open = fuse_exfat_open;
  reading.release = fuse_exfat_release;
  reading.read = fuse_exfat_read;
  reading.statfs = count_once;
  reading.init = fuse_exfat_init;
  char name[] = "exfat";
  char *words[] = {name, NULL};
  struct fuse_args arguments = FUSE_ARGS_INIT(1, words);
  struct fuse_chan *channel = fuse_kern_chan_new(fuse_file);
  return channel ? fuse_new(channel, &arguments, &reading, sizeof reading, NULL) : NULL;
}

static int read_disk(const char *root, const char *device) {
  const struct confine_limits limits = {EXFAT_MEMORY_MB, 0};
  if (confine_to(root, CONFINE_EXFAT_ID) || confine_lock(&limits)) return -1;
  alarm(EXFAT_READ_SECONDS);
  const int failed = exfat_mount(&ef, device, "ro");
  alarm(0);
  return failed ? -1 : 0;
}

static int count_once(const char *path, struct statvfs *space) {
  static struct statvfs counted;
  static int known;
  if (!known && fuse_exfat_statfs(path, &counted)) return -EIO;
  known = 1;
  *space = counted;
  return 0;
}

static int serve(struct fuse *files) {
  struct fuse_session *session = fuse_get_session(files);
  struct fuse_chan *channel = fuse_session_next_chan(session, NULL);
  const size_t size = fuse_chan_bufsize(channel);
  char *request = malloc(size);
  while (request && !fuse_session_exited(session)) {
    struct fuse_chan *from = channel;
    const int got = fuse_chan_recv(&from, request, size);
    if (got == -EINTR) continue;
    if (got <= 0) return got;
    alarm(EXFAT_REQUEST_SECONDS);
    fuse_session_process(session, request, (size_t)got, from);
    alarm(0);
  }
  return request ? 0 : -1;
}
