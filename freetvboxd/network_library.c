#define _GNU_SOURCE
#include <sys/resource.h>
#include <signal.h>
#include <strings.h>
#include <sys/syscall.h>
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <pthread.h>
#include <errno.h>
#include <fcntl.h>
#include "network_library.h"
#include "storage_cleanup.h"
#include "game_files.h"
struct mt_entry *mt_list;
int mt_count,mt_busy,mt_ready=-1;
const char *mt_status="Connect to Network";
static pthread_mutex_t lock=PTHREAD_MUTEX_INITIALIZER;
static int done,requested,incoming_count;
static const char *result;
static struct mt_entry *incoming;
static struct mt_entry task;
static struct mt_config candidate;
static int testing;
#define CONFIG_FILE MT_CACHE "storage.conf"
#define SMB_PROGRAM "/usr/local/bin/mighty-smb"

static void wipe(void *p,size_t n){
  volatile unsigned char *v=p;
  while(n--)*v++=0;
}
static int lan_ip(const char *ip){
  struct in_addr addr;
  if(inet_pton(AF_INET,ip,&addr)!=1)return 0;
  uint32_t n=ntohl(addr.s_addr);
  return (n>>24)==10 || (n>>20)==0xac1 || (n>>16)==0xc0a8;
}
static int clean_text(const char *text){
  for(;*text;text++)if((unsigned char)*text<32 || *text==127)return 0;
  return 1;
}
static int valid_config(const struct mt_config *c){
  if(!c->smb)return 1;
  if(!lan_ip(c->ip)||!c->user[0]||!c->password[0]||!c->share[0]||
     !clean_text(c->user)||!clean_text(c->password)||!clean_text(c->share)||
     !clean_text(c->folder)||strpbrk(c->share,"/\\")||strchr(c->folder,'\\')||
     !strcmp(c->share,".")||!strcmp(c->share,".."))return 0;
  for(const char *p=c->folder;*p;){
    size_t n=strcspn(p,"/");
    if(!n||(n==1&&*p=='.')||(n==2&&!strncmp(p,"..",2)))return 0;
    if(!p[n])break;
    p+=n+1;
    if(!*p)return 0;
  }
  return 1;
}
static int read_config(struct mt_config *c){
  memset(c,0,sizeof *c);
  int fd=open(CONFIG_FILE,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
  if(fd<0)return errno==ENOENT; /* Existing HTTPS installations. */
#if defined(__GLIBC__) && defined(SYS_fstat64)
  struct stat64 st;
  int stat_ok=!syscall(SYS_fstat64,fd,&st);
#else
  struct stat st;
  int stat_ok=!fstat(fd,&st);
#endif
  int ok=stat_ok&&S_ISREG(st.st_mode)&&!(st.st_mode&077)&&
    st.st_uid==geteuid()&&st.st_size==(off_t)sizeof *c&&read(fd,c,sizeof *c)==sizeof *c;
  close(fd);
  return ok&&(c->smb==0||c->smb==1)&&!c->ip[31]&&!c->user[95]&&!c->password[127]&&
    !c->share[95]&&!c->folder[255]&&valid_config(c);
}
int mt_config_load(struct mt_config *out){
  int ok=read_config(out);
  wipe(out->password,sizeof out->password);
  if(!ok)memset(out,0,sizeof *out);
  return ok;
}
static void reset_library(void){
  free(mt_list);mt_list=NULL;mt_count=0;mt_ready=-1;
  mt_status="Connect to Network";
}
int mt_config_forget(void){
  if(mt_busy)return 0;
  int folder=open(MT_BASE MT_DIR,O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
  if(folder<0&&errno!=ENOENT)return 0;
  if(folder>=0){
    int failed=storage_clear_login(folder);
    close(folder);
    if(failed)return 0;
  }
  reset_library();
  return 1;
}
int mt_config_save(const struct mt_config *cfg){
  if(mt_busy||!cfg)return 0;
  struct mt_config c={0},old={0};
  int ok=0;
  if(cfg->smb){
    c.smb=1;
    #define COPY_FIELD(k) do { if(!memchr(cfg->k,0,sizeof cfg->k))goto done; strcpy(c.k,cfg->k); } while(0)
    COPY_FIELD(ip);COPY_FIELD(user);COPY_FIELD(password);COPY_FIELD(share);COPY_FIELD(folder);
    #undef COPY_FIELD
    if(!*c.password&&read_config(&old)&&!strcmp(c.ip,old.ip)&&!strcmp(c.user,old.user))
      strcpy(c.password,old.password);
    if(!valid_config(&c))goto done;
  }else{
    if(!read_config(&old))goto done;
    c=old;c.smb=0;
  }
  if(mkdir(MT_CACHE,0700)&&errno!=EEXIST)goto done;
  candidate=c;
  testing=1;
  mt_request(-1);
  ok=mt_busy;
  if(!ok){testing=0;wipe(&candidate,sizeof candidate);}
done:
  wipe(&c,sizeof c);wipe(&old,sizeof old);
  return ok;
}
static int persist_config(const struct mt_config *c){
  char tmp[]=MT_CACHE ".storage-XXXXXX";
  int fd=mkstemp(tmp);
  if(fd<0)return 0;
  int ok=!fchmod(fd,0600)&&write(fd,c,sizeof *c)==sizeof *c&&!fsync(fd);
  if(close(fd)||!ok||rename(tmp,CONFIG_FILE)){unlink(tmp);ok=0;}
  return ok;
}

/* Supply credentials before fork on a private pipe. No shell or command-line secrets. */
static int smb_fetch(const struct mt_config *c,const char *name,unsigned limit){
  char request[800];
  int len=snprintf(request,sizeof request,"%s\n%s\n%s\n%s\n%s\n%s%s",
    c->ip,c->user,c->password,c->share,c->folder,name?name:"",name?"\n":"");
  int fds[2];
  if(len<=0||len>=(int)sizeof request||pipe2(fds,O_CLOEXEC)){
    wipe(request,sizeof request);return 0;
  }
  int sent=write(fds[1],request,len)==len;
  close(fds[1]);wipe(request,sizeof request);
  unlink(MT_CACHE ".partial");
  int out=open(MT_CACHE ".partial",O_CREAT|O_EXCL|O_WRONLY|O_CLOEXEC,0600);
  if(!sent||out<0){if(out>=0)close(out);close(fds[0]);return 0;}
  struct rlimit max={limit+1,limit+1};
  pid_t pid=fork();
  if(pid==0){
    int nullfd=open("/dev/null",O_WRONLY);
    if(dup2(nullfd,2)<0||dup2(fds[0],0)<0||dup2(out,1)<0||setrlimit(RLIMIT_FSIZE,&max))_exit(126);
    char *args[]={"/sbin/chroot",MT_BASE,SMB_PROGRAM,NULL};
    char *env[]={"PATH=/usr/bin:/bin","HOME=/","LC_ALL=C.UTF-8",NULL};
    execve(args[0],args,env);
    _exit(127);
  }
  close(fds[0]);close(out);
  if(pid<0)return 0;
  int status;
  /* Allow the helper's 90s/3600s alarm to fire before the parent watchdog. */
  for(int left=((name?3600:90)+5)*20;left>0;--left){
    pid_t r=waitpid(pid,&status,WNOHANG);
    if(r==pid){
      if(WIFSIGNALED(status)&&WTERMSIG(status)==SIGALRM)return -1;
      return WIFEXITED(status)&&WEXITSTATUS(status)==0;
    }
    if(r<0&&errno!=EINTR)return 0;
    usleep(50000);
  }
  kill(pid,SIGKILL);
  while(waitpid(pid,&status,0)<0&&errno==EINTR){}
  return -1;
}
static int by_system(const void *a,const void *b){
  const struct mt_entry *x=a,*y=b;
  return x->system==y->system?strcasecmp(x->name,y->name):x->system-y->system;
}
static int smb_index(FILE *fp){
  char line[512];
  incoming=calloc(MT_LIMIT,sizeof *incoming);
  if(!incoming)return 0;
  incoming_count=0;
  while(fgets(line,sizeof line,fp)){
    if(!strcmp(line,"END\n")){
      qsort(incoming,incoming_count,sizeof *incoming,by_system);
      return fgetc(fp)==EOF&&!ferror(fp);
    }
    char *end;
    unsigned long bytes=strtoul(line,&end,10);
    if(*end!='\t'||!strchr(line,'\n'))return 0;
    char *name=end+1;
    name[strcspn(name,"\n")]=0;
    if(!game_file_name_allowed(name)||!bytes||bytes>1073741824UL||
       (long)bytes>game_file_bytes_limit(name))continue;
    const char *ext=strrchr(name,'.');
    if(!ext||!strcasecmp(ext,".cue")||!strcasecmp(ext,".bin"))continue;
    if(incoming_count>=MT_LIMIT)return 0;
    struct mt_entry *e=&incoming[incoming_count++];
    strcpy(e->name,name);e->bytes=bytes;
    e->system=game_file_extension_system(name)-1;
    if(!strcasecmp(ext,".gbc"))e->system=GAME_SYSTEM_GBC-1;
    if(e->system<0||e->system>=UI_GAME_SYSTEM_COUNT)return 0;
  }
  return 0;
}

static int fetch(const char *resource,unsigned limit) {
  char url[160],max[24],ip[32];
  FILE *cfg=fopen(MT_CACHE "host","r");
  if(!cfg)return 0;
  struct in_addr addr;
  char extra;
  int ok=fscanf(cfg,"%31s %c",ip,&extra)==1 && inet_pton(AF_INET,ip,&addr)==1;
  fclose(cfg);
  if(!ok)return 0;
  uint32_t n=ntohl(addr.s_addr);
  if((n>>24)!=10 && (n>>20)!=0xac1 && (n>>16)!=0xc0a8)return 0;
  snprintf(url,sizeof url,"https://%s:8792/v1/%s",ip,resource);
  snprintf(max,sizeof max,"%u",limit);
  unlink(MT_CACHE ".partial");
  pid_t child=fork();
  if(child<0)return 0;
  if(child==0){
    char *args[]={"/sbin/chroot",MT_BASE,"/usr/bin/curl","-q","--silent","--fail","--proto","=https",
      "--cacert",MT_DIR "/server.pem","--connect-timeout","4","--max-time",limit>4000000?"3600":"25",
      "--speed-limit","512","--speed-time","15","--max-filesize",max,"--output",MT_DIR "/.partial",url,NULL};
    char *env[]={"PATH=/usr/bin:/bin",NULL};
    execve(args[0],args,env);
    _exit(127);
  }
  int st=0;
  pid_t ret;
  do ret=waitpid(child,&st,0);while(ret<0 && errno==EINTR);
  if(ret!=child||!WIFEXITED(st))return 0;
  return WEXITSTATUS(st)==28?-1:WEXITSTATUS(st)==0;
}
static int read_index(FILE *fp){
  char line[256];
  if(!fgets(line,sizeof line,fp)||strcmp(line,"MIGHTY1\n"))return 0;
  incoming=calloc(MT_LIMIT,sizeof *incoming);
  if(!incoming)return 0;
  incoming_count=0;
  while(fgets(line,sizeof line,fp)){
    if(!strcmp(line,"END\n"))return fgetc(fp)==EOF&&!ferror(fp);
    if(incoming_count>=MT_LIMIT)return 0;
    struct mt_entry *e=incoming+incoming_count;
    int n=0;
    if(sscanf(line,"%1d\t%64[0-9a-f]\t%10u\t%95[^\n]%n",&e->system,e->id,&e->bytes,e->name,&n)!=4 ||
       line[n]!='\n'||strlen(e->id)!=64||e->system<0||e->system>=UI_GAME_SYSTEM_COUNT||
       !game_file_name_allowed(e->name)||!e->bytes||game_file_bytes_limit(e->name)<(long)e->bytes || e->bytes>1073741824u)return 0;
    /* A single download cannot supply the tracks referenced by a cue sheet. */
    if(!strcasecmp(strrchr(e->name,'.'),".cue"))continue;
    if(incoming_count && incoming[incoming_count-1].system>e->system)return 0;
    incoming_count++;
  }
  return 0;
}
static int matches_system(int listed,enum game_system actual){
  int expected=listed+1;
  if(actual==GAME_SYSTEM_NONE)return 0;
  return (int)actual==expected ||
    ((expected==GAME_SYSTEM_GB||expected==GAME_SYSTEM_GBC)&&
     (actual==GAME_SYSTEM_GB||actual==GAME_SYSTEM_GBC));
}

/* Markers contain exactly one validated basename. Never remove arbitrary files
 * when the marker is truncated, unreadable or contains a path. */
static int cache_marker(int dir,const char *marker,char name[GAME_NAME_LIMIT]){
  name[0]=0;
  int fd=openat(dir,marker,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
  if(fd<0)return errno==ENOENT;
  ssize_t n=read(fd,name,GAME_NAME_LIMIT);
  if(close(fd)||n<=0||n>=GAME_NAME_LIMIT||memchr(name,0,n))return 0;
  name[n]=0;
  return game_file_name_allowed(name);
}

/* On interruption, finish the switch if the new file landed. Otherwise
 * discard the intent and leave the previous cache entry untouched. */
static int finish_cache(int dir){
  char old[GAME_NAME_LIMIT],next[GAME_NAME_LIMIT];
  if(!cache_marker(dir,".pending",next))return 0;
  if(!*next)return 1;
  int fd=openat(dir,next,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
  if(fd<0)return errno==ENOENT&&!unlinkat(dir,".pending",0);
  close(fd);
  if(!cache_marker(dir,".current",old))return 0;
  if(*old&&strcmp(old,next)&&unlinkat(dir,old,0)&&errno!=ENOENT)return 0;
  return !renameat(dir,".pending",dir,".current")&&!fsync(dir);
}

static int store_game(int dir,const char *name){
  char old[GAME_NAME_LIMIT];
  if(!game_file_name_allowed(name)||!finish_cache(dir)||!cache_marker(dir,".current",old))return 0;
  if(strcmp(name,old)){
    int existing=openat(dir,name,O_RDONLY|O_NOFOLLOW|O_CLOEXEC|O_NONBLOCK);
    if(existing>=0){close(existing);return 0;}
    if(errno!=ENOENT)return 0;
  }
  if(unlinkat(dir,".current.tmp",0)&&errno!=ENOENT)return 0;
  int fd=openat(dir,".current.tmp",O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC,0600);
  if(fd<0)return 0;
  size_t n=strlen(name);
  int ok=write(fd,name,n)==(ssize_t)n&&!fsync(fd);
  if(close(fd)||!ok||renameat(dir,".current.tmp",dir,".pending")){
    unlinkat(dir,".current.tmp",0);
    return 0;
  }
  return !fsync(dir)&&!renameat(dir,".partial",dir,name)&&!fsync(dir)&&finish_cache(dir);
}

static const char *download(const struct mt_config *cfg) {
  if(requested>=0){
    int dir=open(MT_CACHE,O_DIRECTORY|O_RDONLY|O_CLOEXEC);
    if(dir<0)return "Cache unavailable";
    int ok=finish_cache(dir);
    close(dir);
    if(!ok)return "Cannot clean up game cache";
  }
  if(cfg->smb){
    if(access(MT_BASE SMB_PROGRAM,X_OK))return "Install the SMB helper first";
    int status=smb_fetch(cfg,requested<0?NULL:task.name,requested<0?4000000:task.bytes);
    if(status<0)return "SMB timed out - retry";
    if(!status)return requested<0?"SMB failed - check login and share":"SMB download failed - refresh list";
    if(requested<0){
      FILE *list=fopen(MT_CACHE ".partial","r");
      if(!list)return "Cache unavailable";
      int ok=smb_index(list);
      fclose(list);
      return ok?NULL:"Invalid or oversized SMB list";
    }
  }else{
    if(access(MT_CACHE "host",R_OK)||access(MT_CACHE "server.pem",R_OK))return "Network setup needed";
    if(requested<0){
      int status=fetch("list",2000000);
      if(status<0)return "Network timed out - retry";
      if(!status)return "Network offline - OK to retry";
      FILE *f=fopen(MT_CACHE ".partial","r");
      if(!f)return "Library unavailable";
      int ok=read_index(f);fclose(f);
      return ok?NULL:"Invalid library list";
    }
    char resource[80];
    snprintf(resource,sizeof resource,"game/%s",task.id);
    int status=fetch(resource,task.bytes);
    if(status<0)return "Download timed out - retry";
    if(!status)return "Download failed - refresh list";
  }
  FILE *f=fopen(MT_CACHE ".partial","rb");
  if(!f)return "Cache unavailable";
  unsigned char header[GAME_HEADER_BYTES];
  size_t n=fread(header,1,sizeof header,f);
  int full=!ferror(f)&&!fseek(f,0,SEEK_END) && ftell(f)==(long)task.bytes;
  int synced=!fsync(fileno(f));
  if(fclose(f)||!synced)return "Cannot store game";
  enum game_system sys=game_file_system(task.name,header,n);
  if(!full||!matches_system(task.system,sys))return "Invalid game file";
  task.detected=sys;
  int dir=open(MT_CACHE,O_DIRECTORY|O_RDONLY|O_CLOEXEC);
  if(dir<0)return "Cache unavailable";
  int ok=store_game(dir,task.name);
  close(dir);
  return ok?NULL:"Cannot update game cache";
}
static const char *test_and_save(const char *(*list)(const struct mt_config *)){
  const char *out=list(&candidate);
  if(!out&&!persist_config(&candidate))out="Connected but could not save";
  wipe(&candidate,sizeof candidate);
  return out;
}
static void *worker(void *unused){
  (void)unused;
  struct mt_config cfg;
  const char *out;
  if(testing){
    out=test_and_save(download);
  }else out=read_config(&cfg)?download(&cfg):"Check storage settings";
  wipe(&cfg,sizeof cfg);
  unlink(MT_CACHE ".partial");
  pthread_mutex_lock(&lock);
  result=out;done=1;
  pthread_mutex_unlock(&lock);
  return NULL;
}
void mt_request(int index){
  if(mt_busy||index < -1||index>=mt_count)return;
  requested=index;
  if(index>=0){task=mt_list[index];mt_ready=-1;}
  mt_status=testing?"Testing before saving...":index<0?"Connecting to Network...":"Downloading game...";
  mt_busy=1;
  pthread_t thread;
  if(pthread_create(&thread,NULL,worker,NULL)){mt_busy=0;mt_status="Please try again";}
  else pthread_detach(thread);
}
int mt_collect(void){
  if(!mt_busy)return 0;
  pthread_mutex_lock(&lock);
  if(!done){pthread_mutex_unlock(&lock);return 0;}
  done=0;mt_busy=0;
  testing=0;
  if(result){mt_status=result;free(incoming);}
  else if(requested<0){
    free(mt_list);mt_list=incoming;mt_count=incoming_count;mt_ready=-1;
    mt_status=mt_count?"Refresh library":"No games - OK to refresh";
  }else{mt_list[requested].detected=task.detected;mt_ready=requested;mt_status="Refresh library";}
  incoming=NULL;
  pthread_mutex_unlock(&lock);
  return result?-1:requested<0?1:2;
}
int mt_check(void){
  FILE *f=tmpfile();
  if(!f)return 1;
  fputs("MIGHTY1\n0\t0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\t40976\tDemo.nes\n"
        "8\t0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef\t512\tDisc.CUE\nEND\n",f);
  rewind(f);
  int ok=read_index(f)&&incoming_count==1&&!strcmp(incoming[0].name,"Demo.nes");
  free(incoming);incoming=NULL;fclose(f);
  if(!ok||game_file_name_allowed("../outside.nes"))return 2;
  puts("Network library list and filename checks OK");
  f=tmpfile();
  if(!f)return 4;
  fputs("4096\tDemo.sfc\n1\t../outside.nes\n1048576000\tHuge.gb\n"
        "40976\tDemo.nes\n512\tDisc.cue\nEND\n",f);
  rewind(f);
  ok=smb_index(f)&&incoming_count==2&&incoming[0].system==GAME_SYSTEM_NES-1&&
     incoming[1].system==GAME_SYSTEM_SNES-1;
  free(incoming);incoming=NULL;fclose(f);
  if(!ok||lan_ip("127.0.0.1")||lan_ip("203.0.113.4"))return 5;
  puts("SMB catalogue filtering and console ordering OK");
  if(!matches_system(GAME_SYSTEM_GB-1,GAME_SYSTEM_GBC)||
     !matches_system(GAME_SYSTEM_GBC-1,GAME_SYSTEM_GB)||
     matches_system(GAME_SYSTEM_GB-1,GAME_SYSTEM_NONE)||
     matches_system(GAME_SYSTEM_GB-1,GAME_SYSTEM_GBA))return 6;
  puts("Network Game Boy header selection OK");
  mt_request(-1);
  while(mt_busy){usleep(20000);mt_collect();}
  printf("Network: %s, %d games\n",mt_status,mt_count);
  if(mt_count==100 && !strcmp(mt_list[0].name,"Test 0.nes") && access(MT_CACHE ".test-mode",F_OK)==0){
    mt_request(0);while(mt_busy){usleep(20000);mt_collect();}
    if(mt_ready!=0){puts(mt_status);return 3;}
    puts("Network test cartridge cached and header validated");
  }
  return 0;
}
