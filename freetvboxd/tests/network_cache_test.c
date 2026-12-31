/* Exercise internal helpers without connecting to a share or using the real cache. */
#include "../network_library.c"
#undef NDEBUG
#include <assert.h>

static void create_file(int dir,const char *name,const char *data){
  int fd=openat(dir,name,O_WRONLY|O_CREAT|O_EXCL,0600);
  assert(fd>=0);
  assert(write(fd,data,strlen(data))==(ssize_t)strlen(data));
  assert(!close(fd));
}

int main(void){
  char path[]="/tmp/mighty-cache-test-XXXXXX";
  assert(mkdtemp(path));
  int dir=open(path,O_DIRECTORY|O_RDONLY);
  assert(dir>=0);
  char current[GAME_NAME_LIMIT];
  create_file(dir,".partial","first");
  assert(store_game(dir,"A.gb"));
  assert(cache_marker(dir,".current",current)&&!strcmp(current,"A.gb"));
  create_file(dir,".pending","B.gb");
  assert(finish_cache(dir));
  assert(!faccessat(dir,"A.gb",F_OK,0));
  assert(cache_marker(dir,".current",current)&&!strcmp(current,"A.gb"));
  create_file(dir,".pending","B.gb");
  create_file(dir,"B.gb","second");
  assert(finish_cache(dir));
  assert(faccessat(dir,"A.gb",F_OK,0)&&errno==ENOENT);
  assert(cache_marker(dir,".current",current)&&!strcmp(current,"B.gb"));
  create_file(dir,".partial","third");
  create_file(dir,"unrelated.gb","keep.gb");
  assert(!store_game(dir,"unrelated.gb"));
  assert(cache_marker(dir,"unrelated.gb",current)&&!strcmp(current,"keep.gb"));
  assert(store_game(dir,"B.gb"));
  create_file(dir,".pending","../escape.gb");
  assert(!finish_cache(dir));
  assert(!unlinkat(dir,".pending",0));
  assert(!unlinkat(dir,"unrelated.gb",0));
  assert(!unlinkat(dir,"B.gb",0));
  assert(!unlinkat(dir,".current",0));
  assert(!close(dir));
  assert(!rmdir(path));
  puts("Network cache recovery and replacement OK");
  return 0;
}
