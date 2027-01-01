#ifndef FREETVBOX_FOLDER_READER_H
#define FREETVBOX_FOLDER_READER_H

struct folder_reader;

struct folder_entry {
  const char *name;
  int type;
};

struct folder_reader *folder_open(const char *path);
struct folder_reader *folder_open_descriptor(int descriptor);
int folder_next(struct folder_reader *folder, struct folder_entry *entry);
int folder_descriptor(const struct folder_reader *folder);
void folder_close(struct folder_reader *folder);

#endif
