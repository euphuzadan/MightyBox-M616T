/* Alpine/musl. Link dynamically with -Wl,--export-dynamic -lsmbclient.
 * stdin: IPv4, username, password, share, relative folder, optional basename
 * (one LF per field, then EOF). stdout is reserved for the daemon protocol. */
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
#include <libsmbclient.h>

static struct in_addr target;
static char ip[INET_ADDRSTRLEN], user[256], password[512], share[256];

/* Samba can reuse credentials on DFS referrals without invoking auth again.
 * Interpose its dynamically linked connect calls, including reconnects. */
int connect(int fd, const struct sockaddr *sa, socklen_t len)
{
    if (sa && len >= sizeof(sa->sa_family)) {
        if (sa->sa_family == AF_UNIX)
            return syscall(SYS_connect, fd, sa, len);
        if (sa->sa_family == AF_INET && len == sizeof(struct sockaddr_in)) {
            struct sockaddr_in dest;
            memcpy(&dest, sa, sizeof(dest));
            if (target.s_addr && dest.sin_addr.s_addr == target.s_addr &&
                dest.sin_port == htons(445))
                return syscall(SYS_connect, fd, &dest, sizeof(dest));
        }
    }
    errno = EACCES;
    return -1;
}

static void auth(const char *host, const char *service, char *domain, int nd,
                 char *name, int nn, char *secret, int ns)
{
    (void)domain;
    (void)nd;
    if (!host || strcmp(host, ip) || !service || strcmp(service, share) ||
        nn <= (int)strlen(user) || ns <= (int)strlen(password))
        _exit(3);
    strcpy(name, user);
    strcpy(secret, password);
}

/* Distinguish clean EOF from truncation and reject embedded NULs. */
static int field(char *buf, size_t capacity)
{
    size_t n = 0;
    for (;;) {
        int c = getchar();
        if (c == EOF) return n || ferror(stdin) ? -1 : 0;
        if (c == '\n') {
            buf[n] = 0;
            return 1;
        }
        if (c < 32 || c == 127 || n + 1 >= capacity) return -1;
        buf[n++] = (char)c;
    }
}

static int component(const char *s)
{
    if (!s || !*s || strpbrk(s, "/\\:*?\"<>|")) return 0;
    size_t n = strlen(s);
    if (n > 255 || s[n-1] == '.' || s[n-1] == ' ') return 0;
    for (; *s; ++s)
        if ((unsigned char)*s < 32 || *s == 127) return 0;
    return 1;
}

/* Worst case is three bytes per input byte plus separators and prefix. */
static char url[3 * (256 + 1024 + 256) + 64];
static int append(const char *s)
{
    static const char hex[] = "0123456789ABCDEF";
    if (!component(s)) return 0;
    char *p = url + strlen(url);
    *p++ = '/';
    while (*s) {
        unsigned char c = *s++;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || strchr("-._~", c)) {
            *p++ = c;
        } else {
            *p++ = '%';
            *p++ = hex[c >> 4];
            *p++ = hex[c & 15];
        }
    }
    *p = 0;
    return 1;
}

static int list(SMBCCTX *ctx)
{
    SMBCFILE *dir = smbc_getFunctionOpendir(ctx)(ctx, url);
    if (!dir) return 0;
    int ok = 0;
    for (;;) {
        errno = 0;
        const struct libsmb_file_info *f = smbc_getFunctionReaddirPlus(ctx)(ctx, dir);
        if (!f) {
            ok = errno == 0;
            break;
        }
        /* Exclude directories and reparse points. */
        if ((f->attrs & (0x10 | 0x400)) || !component(f->name)) continue;
        if (printf("%" PRIu64 "\t%s\n", f->size, f->name) < 0) break;
    }
    return smbc_getFunctionClosedir(ctx)(ctx, dir) == 0 && ok && puts("END") >= 0;
}

static int download(SMBCCTX *ctx)
{
    SMBCFILE *file = smbc_getFunctionOpen(ctx)(ctx, url, O_RDONLY, 0);
    if (!file) return 0;
    static unsigned char buf[65536];
    ssize_t n;
    while ((n = smbc_getFunctionRead(ctx)(ctx, file, buf, sizeof(buf))) > 0)
        if (fwrite(buf, 1, n, stdout) != (size_t)n) break;
    return smbc_getFunctionClose(ctx)(ctx, file) == 0 && n == 0;
}

int main(void)
{
    char folder[1024], filename[256];
    struct rlimit limit = {0, 0};
    if (setrlimit(RLIMIT_CORE, &limit) || !freopen("/dev/null", "w", stderr))
        return 1;
    alarm(15);
    if (field(ip, sizeof(ip)) != 1 || inet_pton(AF_INET, ip, &target) != 1 ||
        !target.s_addr || field(user, sizeof(user)) != 1 || !*user ||
        field(password, sizeof(password)) != 1 ||
        field(share, sizeof(share)) != 1 || field(folder, sizeof(folder)) != 1)
        return 2;
    int fetch = field(filename, sizeof(filename));
    if (fetch < 0 || getchar() != EOF || ferror(stdin)) return 2;
    snprintf(url, sizeof(url), "smb://%s", ip);
    if (!append(share)) return 2;
    if (*folder) {
        char *rest = folder;
        while (rest)
            if (!append(strsep(&rest, "/"))) return 2;
    }
    if (fetch && !append(filename)) return 2;

    alarm(fetch ? 3600 : 90);
    SMBCCTX *ctx = smbc_new_context();
    if (!ctx) return 3;
    smbc_setDebug(ctx, 0);
    smbc_setOptionDebugToStderr(ctx, 1);
    smbc_setTimeout(ctx, 10000);
    smbc_setPort(ctx, 445);
    smbc_setOptionUseKerberos(ctx, 0);
    smbc_setOptionNoAutoAnonymousLogin(ctx, 1);
    smbc_setOptionUrlEncodeReaddirEntries(ctx, 0);
    smbc_setFunctionAuthData(ctx, auth);
    if (!smbc_init_context(ctx) || !smbc_setOptionProtocols(ctx, "SMB2", "SMB3"))
        return 3;
    int ok = fetch ? download(ctx) : list(ctx);
    smbc_free_context(ctx, 1);
    return ok && fflush(stdout) == 0 && !ferror(stdout) ? 0 : 4;
}
