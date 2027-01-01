#define _GNU_SOURCE
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <unistd.h>

#define FILES 1500
#define NAME_FORMAT "a file with a rather long name so that one read is not enough %04d.bin"

static int reads_before_error = -1;
static int error_to_give;

#ifdef __linux__
static long read_with_faults(long number, int descriptor, void *buffer, size_t size) {
  if (reads_before_error == 0) {
    errno = error_to_give;
    return -1;
  }
  if (reads_before_error > 0) reads_before_error--;
  return syscall(number, descriptor, buffer, size);
}
#define syscall read_with_faults
#else
static struct dirent *read_with_faults(DIR *directory) {
  if (reads_before_error == 0) {
    errno = error_to_give;
    return NULL;
  }
  if (reads_before_error > 0) reads_before_error--;
  return readdir(directory);
}
#define readdir read_with_faults
#endif
#include "../folder_reader.c"
#undef syscall
#undef readdir

static int failures;
static char root[] = "/tmp/folder-reader-XXXXXX";

static void test_every_name_comes_once(void);
static void test_an_error_is_not_the_end(void);
static void test_a_removed_folder_ends(void);
static void test_what_is_no_folder(void);
static int read_all(int *last_answer);
static void expect(int passed, const char *what);

int main(void) {
  if (!mkdtemp(root) || chdir(root)) return 1;
  for (int i = 0; i < FILES; i++) {
    char name[120];
    snprintf(name, sizeof name, NAME_FORMAT, i);
    close(open(name, O_CREAT | O_WRONLY, 0644));
  }
  test_every_name_comes_once();
  test_an_error_is_not_the_end();
  test_a_removed_folder_ends();
  test_what_is_no_folder();
  char command[80];
  snprintf(command, sizeof command, "rm -r '%s'", root);
  if (system(command)) failures++;
  if (failures) return 1;
  printf("folder_reader_test: all passed\n");
  return 0;
}

static void test_every_name_comes_once(void) {
  static char seen[FILES];
  struct folder_reader *folder = folder_open(root);
  struct folder_entry entry;
  int others = 0;
  int answer;
  while ((answer = folder_next(folder, &entry)) > 0) {
    int number = -1;
    if (sscanf(entry.name, NAME_FORMAT, &number) != 1) others++;
    else seen[number]++;
    if (number >= 0) expect(entry.type == DT_REG || entry.type == DT_UNKNOWN, "a file has its type");
  }
  folder_close(folder);
  expect(answer == 0, "the end is the end");
  expect(others == 2, "the folder and its parent come too");
  for (int i = 0; i < FILES; i++) expect(seen[i] == 1, "each name comes once");
}

static void test_an_error_is_not_the_end(void) {
  static const int errors[] = {EOVERFLOW, EIO};
  for (size_t i = 0; i < sizeof errors / sizeof errors[0]; i++) {
    int answer = 0;
    error_to_give = errors[i];
    reads_before_error = 0;
    expect(read_all(&answer) == 0 && answer == -1, "an error before the first name is told");
    expect(errno == errors[i], "the reason is kept");
    reads_before_error = 1;
    const int found = read_all(&answer);
    expect(found > 0 && found < FILES && answer == -1, "an error after some names is told");
  }
  reads_before_error = -1;
}

static void test_a_removed_folder_ends(void) {
  int answer = -1;
  error_to_give = ENOENT;
  reads_before_error = 0;
  expect(read_all(&answer) == 0 && answer == 0, "a folder that was removed has no names");
  reads_before_error = -1;
}

static void test_what_is_no_folder(void) {
  char file[120];
  snprintf(file, sizeof file, NAME_FORMAT, 0);
  expect(!folder_open("missing"), "a missing folder does not open");
  expect(!folder_open(file), "a file does not open as a folder");
}

static int read_all(int *last_answer) {
  struct folder_reader *folder = folder_open(root);
  struct folder_entry entry;
  int found = 0;
  while ((*last_answer = folder_next(folder, &entry)) > 0) found++;
  const int error = errno;
  folder_close(folder);
  errno = error;
  return found;
}

static void expect(int passed, const char *what) {
  if (passed) return;
  printf("FAIL folder_reader_test: %s\n", what);
  failures++;
}
