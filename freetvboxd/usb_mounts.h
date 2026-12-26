#ifndef FREETVBOX_USB_MOUNTS_H
#define FREETVBOX_USB_MOUNTS_H

#define USB_MOUNT_PATH_LIMIT 256
#define USB_MOUNT_DEVICE_LIMIT 32
#define USB_MOUNT_LIMIT 16

struct usb_mount_sources {
  const char *mounts_file;
  const char *devices_folder;
  const char *data_mount;
};

struct usb_mount {
  char device[USB_MOUNT_DEVICE_LIMIT];
  char path[USB_MOUNT_PATH_LIMIT];
};

struct usb_mount_sources usb_mounts_of_box(void);
int usb_mounts_read(const struct usb_mount_sources *sources, struct usb_mount *out, int limit);
int usb_mounts_unmounted(const struct usb_mount_sources *sources,
  char devices[][USB_MOUNT_DEVICE_LIMIT], int limit);
int usb_mounts_folders(const struct usb_mount_sources *sources, const char *name,
  char folders[][USB_MOUNT_PATH_LIMIT], int limit);

#endif
