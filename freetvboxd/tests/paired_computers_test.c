#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "developer_access.h"

#define INSTALLER_KEY "ssh-ed25519 " \
  "AAAAC3NzaC1lZDI1NTE5AAAAIEgtKG8vw9p6TVOMPZx7Fsh9C02vbS3Ey4LF5xxa/maq freetvbox-installer"
#define LAPTOP_KEY "ssh-ed25519 " \
  "AAAAC3NzaC1lZDI1NTE5AAAAIEyC0QsIwjRh/CkBeSI4UZFXGDt7plmbdDMIsv4rHCSm laptop"

static int failures;
static char folder[256];
static char authorized[300];

static void expect(int condition, const char *what);
static char *read_file(const char *path);
static void write_file(const char *path, const char *text);

int main(void) {
  snprintf(folder, sizeof folder, "/tmp/paired-computers-test-%d", (int)getpid());
  snprintf(authorized, sizeof authorized, "%s-authorized_keys", folder);
  write_file(authorized, INSTALLER_KEY "\n");
  developer_access_start(folder, authorized);
  struct developer_computer computers[DEVELOPER_COMPUTERS_LIMIT];
  int count = developer_access_computers(computers, DEVELOPER_COMPUTERS_LIMIT);
  expect(count == 1, "the installer key is a paired computer");
  expect(!strcmp(computers[0].name, "freetvbox-installer"), "named by its key comment");
  expect(!computers[0].address[0] && !computers[0].added, "no address or date for it");
  expect(developer_access_add_computer(LAPTOP_KEY, "Jo laptop", "192.168.1.31") ==
    DEVELOPER_ADDED, "a paired computer is added");
  char *text = read_file(authorized);
  expect(text && strstr(text, "IEyC0QsIwjRh") && strstr(text, "IEgtKG8v"),
    "both keys can sign in");
  free(text);
  count = developer_access_computers(computers, DEVELOPER_COMPUTERS_LIMIT);
  expect(count == 2, "two computers listed with developer access off");
  expect(!strcmp(computers[1].address, "192.168.1.31"), "listed with its address");
  expect(computers[1].added > 0, "listed with its date");
  expect(!strcmp(computers[1].name, "Jo laptop"), "listed by the computer name");
  expect(developer_access_remove_computer(computers[1].id) == DEVELOPER_REMOVED, "removed");
  text = read_file(authorized);
  expect(text && !strstr(text, "IEyC0QsIwjRh") && strstr(text, "IEgtKG8v"),
    "the removed key can no longer sign in");
  free(text);
  expect(developer_access_computers(computers, DEVELOPER_COMPUTERS_LIMIT) == 1,
    "one computer left");
  expect(developer_access_remove_computer(computers[0].id) == DEVELOPER_REMOVED,
    "the last computer is removed");
  text = read_file(authorized);
  expect(text && !strstr(text, "ssh-ed25519"), "no key left in authorized_keys");
  free(text);
  expect(developer_access_remove_computer("0123456789abcdef") == DEVELOPER_NOT_FOUND,
    "an unknown id is not found");
  char command[600];
  snprintf(command, sizeof command, "rm -rf %s %s", folder, authorized);
  if (system(command)) printf("cleanup failed\n");
  if (failures) return 1;
  printf("paired_computers_test: all passed\n");
  return 0;
}

static void expect(int condition, const char *what) {
  if (condition) return;
  printf("FAIL paired_computers_test: %s\n", what);
  failures++;
}

static char *read_file(const char *path) {
  FILE *file = fopen(path, "r");
  if (!file) return NULL;
  char *text = calloc(1, 8192);
  if (text) fread(text, 1, 8191, file);
  fclose(file);
  return text;
}

static void write_file(const char *path, const char *text) {
  FILE *file = fopen(path, "w");
  if (!file) return;
  fputs(text, file);
  fclose(file);
}
