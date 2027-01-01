#define _GNU_SOURCE
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <linux/filter.h>
#include <linux/seccomp.h>
#include <signal.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/ptrace.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/uio.h>
#include <sys/wait.h>
#include <sys/user.h>
#include <unistd.h>

#define CUT 99
#define PROCESS_LIMIT 4096
#define FILE_LIMIT 1024
#define SYSCALL_INFO 0x420e
#define AT_FILTER 3
#define ARM_SYSTEM_CALL 0x404
#define END_WITH_TRACER 0x100000
#define FILTER_STOP (SIGTRAP | PTRACE_EVENT_SECCOMP << 8)
#define OPTIONS (PTRACE_O_TRACESECCOMP | PTRACE_O_TRACEFORK | PTRACE_O_TRACEVFORK | \
  PTRACE_O_TRACECLONE | PTRACE_O_TRACEEXEC | END_WITH_TRACER)

struct syscall_info {
  uint8_t op;
  uint8_t padding[3];
  uint32_t arch;
  uint64_t instruction;
  uint64_t stack;
  uint64_t number;
  uint64_t args[6];
  uint64_t rest[2];
};

struct unsaved_file {
  int fd;
  dev_t device;
  ino_t inode;
  off_t saved_size;
};

static const int file_calls[] = {
#ifdef SYS_open
  SYS_open, SYS_rename, SYS_unlink, SYS_rmdir, SYS_mkdir, SYS_chmod,
#endif
#ifdef SYS_renameat
  SYS_renameat,
#endif
#ifdef SYS_renameat2
  SYS_renameat2,
#endif
  SYS_openat, SYS_unlinkat, SYS_mkdirat, SYS_fchmodat, SYS_write, SYS_writev, SYS_pwrite64,
  SYS_sendfile, SYS_fsync, SYS_fdatasync, SYS_sync,
};
#define FILE_CALL_COUNT (sizeof file_calls / sizeof *file_calls)

static const char *folders;
static int lose_unsaved;
static const char *fault;
static pid_t processes[PROCESS_LIMIT];
static int process_count;
static struct unsaved_file unsaved[FILE_LIMIT];
static int unsaved_count;
static char step_text[PATH_MAX * 2];

static int trace(pid_t program, long cut_at);
static void stop_at_file_calls(void);
static void skip_call(pid_t pid);
static int changes_files(pid_t pid, const struct syscall_info *call);
static int path_step(pid_t pid, const char *name, int folder, uint64_t address);
static int file_step(pid_t pid, const char *name, int fd);
static void note_write(pid_t pid, int fd);
static void note_saved(pid_t pid, int fd);
static void forget_unsaved(void);
static void drop_unsaved(void);
static int watched(const char *path);
static void remember_process(pid_t pid);
static void forget_process(pid_t pid);
static void end_all(void);
static void run_fault(void);
static void stop(const char *what);

int main(int argc, char **argv) {
  folders = getenv("CUT_FOLDERS");
  if (argc < 4 || !folders) {
    fprintf(stderr, "Use: CUT_FOLDERS=<folder>[:<folder>] cut-power <step, 0 for no cut> "
      "<keep|lose|/program> <command>\nExit code %d after a cut. lose: files not yet synced lose "
      "their new content. /program: runs before the step, then the command goes on.\n", CUT);
    return 2;
  }
  lose_unsaved = !strcmp(argv[2], "lose");
  if (argv[2][0] == '/') fault = argv[2];
  const pid_t program = fork();
  if (program < 0) stop("fork");
  if (program == 0) {
    if (ptrace(PTRACE_TRACEME, 0, 0, 0)) stop("traceme");
    raise(SIGSTOP);
    stop_at_file_calls();
    execvp(argv[3], argv + 3);
    stop(argv[3]);
  }
  return trace(program, atol(argv[1]));
}

static int trace(pid_t program, long cut_at) {
  int status;
  long steps = 0;
  if (waitpid(program, &status, 0) != program || !WIFSTOPPED(status)) stop("start");
  if (ptrace(PTRACE_SETOPTIONS, program, 0, OPTIONS)) stop("options");
  remember_process(program);
  ptrace(PTRACE_CONT, program, 0, 0);
  for (;;) {
    const pid_t pid = waitpid(-1, &status, __WALL);
    if (pid < 0) stop("wait");
    if (!WIFSTOPPED(status)) {
      forget_process(pid);
      if (pid != program) continue;
      end_all();
      if (fault && cut_at && steps >= cut_at) return CUT;
      return WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
    }
    remember_process(pid);
    int signal_to_pass = 0;
    if (status >> 8 == FILTER_STOP) {
      struct syscall_info call = {0};
      const long read = ptrace(SYSCALL_INFO, pid, sizeof call, &call);
      if (read < 0 && errno != ESRCH) stop("syscall info");
      if (read > 0 && call.op == AT_FILTER && changes_files(pid, &call) && ++steps == cut_at) {
        fprintf(stderr, "CUT before step %ld: %s\n", steps, step_text);
        if (fault) {
          forget_unsaved();
          run_fault();
        } else {
          end_all();
          if (lose_unsaved) drop_unsaved();
          return CUT;
        }
      }
      if (read > 0 && call.number == SYS_sync && !fault) skip_call(pid);
    } else if (WSTOPSIG(status) != SIGTRAP && WSTOPSIG(status) != SIGSTOP) {
      signal_to_pass = WSTOPSIG(status);
    }
    ptrace(PTRACE_CONT, pid, 0, signal_to_pass);
  }
}

static void stop_at_file_calls(void) {
  struct sock_filter filter[FILE_CALL_COUNT + 3];
  size_t length = 0;
  filter[length++] = (struct sock_filter)BPF_STMT(BPF_LD | BPF_W | BPF_ABS,
    offsetof(struct seccomp_data, nr));
  for (size_t i = 0; i < FILE_CALL_COUNT; i++) {
    filter[length++] = (struct sock_filter)BPF_JUMP(BPF_JMP | BPF_JEQ | BPF_K,
      (uint32_t)file_calls[i], (uint8_t)(FILE_CALL_COUNT - i), 0);
  }
  filter[length++] = (struct sock_filter)BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_ALLOW);
  filter[length++] = (struct sock_filter)BPF_STMT(BPF_RET | BPF_K, SECCOMP_RET_TRACE);
  const struct sock_fprog program = {(unsigned short)length, filter};
  if (prctl(PR_SET_NO_NEW_PRIVS, 1, 0, 0, 0)) stop("no new privileges");
  if (prctl(PR_SET_SECCOMP, SECCOMP_MODE_FILTER, &program)) stop("call filter");
}

static void skip_call(pid_t pid) {
#ifdef __aarch64__
  int none = -1;
  struct iovec call = {&none, sizeof none};
  if (ptrace(PTRACE_SETREGSET, pid, ARM_SYSTEM_CALL, &call) && errno != ESRCH) stop("skip call");
#else
  if (ptrace(PTRACE_POKEUSER, pid, offsetof(struct user_regs_struct, orig_rax), -1L) &&
      errno != ESRCH) stop("skip call");
#endif
}

static int changes_files(pid_t pid, const struct syscall_info *call) {
  const uint64_t *args = call->args;
  switch (call->number) {
#ifdef SYS_open
    case SYS_open:
      return (args[1] & (O_CREAT | O_TRUNC)) && path_step(pid, "open", AT_FDCWD, args[0]);
    case SYS_rename: return path_step(pid, "rename", AT_FDCWD, args[0]);
    case SYS_unlink: return path_step(pid, "unlink", AT_FDCWD, args[0]);
    case SYS_rmdir: return path_step(pid, "rmdir", AT_FDCWD, args[0]);
    case SYS_mkdir: return path_step(pid, "mkdir", AT_FDCWD, args[0]);
    case SYS_chmod: return path_step(pid, "chmod", AT_FDCWD, args[0]);
#endif
    case SYS_openat:
      return (args[2] & (O_CREAT | O_TRUNC)) && path_step(pid, "open", (int)args[0], args[1]);
#ifdef SYS_renameat
    case SYS_renameat:
#endif
#ifdef SYS_renameat2
    case SYS_renameat2:
#endif
      return path_step(pid, "rename", (int)args[0], args[1]);
    case SYS_unlinkat: return path_step(pid, "unlink", (int)args[0], args[1]);
    case SYS_mkdirat: return path_step(pid, "mkdir", (int)args[0], args[1]);
    case SYS_fchmodat: return path_step(pid, "chmod", (int)args[0], args[1]);
    case SYS_write:
    case SYS_writev:
    case SYS_pwrite64:
    case SYS_sendfile:
      if (!file_step(pid, "write", (int)args[0])) return 0;
      note_write(pid, (int)args[0]);
      return 1;
    case SYS_fsync:
    case SYS_fdatasync:
      if (!file_step(pid, "fsync", (int)args[0])) return 0;
      note_saved(pid, (int)args[0]);
      return 1;
    case SYS_sync:
      snprintf(step_text, sizeof step_text, "sync");
      forget_unsaved();
      return 1;
  }
  return 0;
}

static int path_step(pid_t pid, const char *name, int folder, uint64_t address) {
  char given[PATH_MAX] = "";
  char base[PATH_MAX] = "";
  struct iovec local = {given, sizeof given - 1};
  struct iovec remote = {(void *)(uintptr_t)address, sizeof given - 1};
  const size_t to_page_end = 4096 - address % 4096;
  if (to_page_end < remote.iov_len) remote.iov_len = to_page_end;
  if (process_vm_readv(pid, &local, 1, &remote, 1, 0) < 0) return 0;
  if (given[0] != '/') {
    char link[64];
    if (folder == AT_FDCWD) snprintf(link, sizeof link, "/proc/%d/cwd", (int)pid);
    else snprintf(link, sizeof link, "/proc/%d/fd/%d", (int)pid, folder);
    const ssize_t length = readlink(link, base, sizeof base - 2);
    if (length < 0) return 0;
    strcpy(base + length, "/");
  }
  char path[PATH_MAX * 2];
  snprintf(path, sizeof path, "%s%s", base, given);
  if (!watched(path)) return 0;
  snprintf(step_text, sizeof step_text, "%s %s", name, path);
  return 1;
}

static int file_step(pid_t pid, const char *name, int fd) {
  char link[64];
  char path[PATH_MAX] = "";
  snprintf(link, sizeof link, "/proc/%d/fd/%d", (int)pid, fd);
  if (readlink(link, path, sizeof path - 1) < 0 || !watched(path)) return 0;
  snprintf(step_text, sizeof step_text, "%s %s", name, path);
  return 1;
}

static void note_write(pid_t pid, int fd) {
  if (!lose_unsaved) return;
  char link[64];
  struct stat facts;
  snprintf(link, sizeof link, "/proc/%d/fd/%d", (int)pid, fd);
  if (stat(link, &facts) || !S_ISREG(facts.st_mode)) return;
  for (int i = 0; i < unsaved_count; i++) {
    if (unsaved[i].inode == facts.st_ino && unsaved[i].device == facts.st_dev) return;
  }
  const int own = open(link, O_WRONLY | O_CLOEXEC);
  if (own < 0 || unsaved_count == FILE_LIMIT) stop("unsaved file");
  unsaved[unsaved_count++] =
    (struct unsaved_file){own, facts.st_dev, facts.st_ino, facts.st_size};
}

static void note_saved(pid_t pid, int fd) {
  char link[64];
  struct stat facts;
  snprintf(link, sizeof link, "/proc/%d/fd/%d", (int)pid, fd);
  if (stat(link, &facts)) return;
  for (int i = 0; i < unsaved_count; i++) {
    if (unsaved[i].inode != facts.st_ino || unsaved[i].device != facts.st_dev) continue;
    close(unsaved[i].fd);
    unsaved[i] = unsaved[--unsaved_count];
    return;
  }
}

static void forget_unsaved(void) {
  while (unsaved_count) close(unsaved[--unsaved_count].fd);
}

static void drop_unsaved(void) {
  for (int i = 0; i < unsaved_count; i++) {
    if (ftruncate(unsaved[i].fd, unsaved[i].saved_size)) stop("truncate");
  }
  forget_unsaved();
}

static int watched(const char *path) {
  for (const char *folder = folders; *folder;) {
    const size_t length = strcspn(folder, ":");
    if (length && !strncmp(path, folder, length) && (path[length] == '/' || !path[length])) return 1;
    folder += length + (folder[length] == ':');
  }
  return 0;
}

static void remember_process(pid_t pid) {
  for (int i = 0; i < process_count; i++) if (processes[i] == pid) return;
  if (process_count == PROCESS_LIMIT) stop("too many processes");
  processes[process_count++] = pid;
}

static void forget_process(pid_t pid) {
  for (int i = 0; i < process_count; i++) {
    if (processes[i] == pid) processes[i] = processes[--process_count];
  }
}

static void end_all(void) {
  for (int i = 0; i < process_count; i++) kill(processes[i], SIGKILL);
  int status;
  for (pid_t pid; (pid = waitpid(-1, &status, __WALL)) > 0 || errno == EINTR;) {
    if (pid > 0 && WIFSTOPPED(status)) kill(pid, SIGKILL);
  }
}

static void run_fault(void) {
  int status = 0;
  const pid_t child = fork();
  if (child == 0) {
    execl(fault, fault, (char *)0);
    _exit(127);
  }
  if (child < 0 || waitpid(child, &status, 0) != child || status) stop(fault);
}

static void stop(const char *what) {
  fprintf(stderr, "cut-power: %s: %s\n", what, strerror(errno));
  exit(2);
}
