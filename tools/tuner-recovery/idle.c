#include <stdio.h>
#include <string.h>
#include <time.h>
#include "cJSON.h"

#define get cJSON_GetObjectItemCaseSensitive
static int is(const cJSON *v, const char *s) {
    return cJSON_IsString(v) && !strcmp(v->valuestring,s);
}
static int check(const char *mode, cJSON *root) {
    cJSON *e;
    if (!strcmp(mode,"box")) {
        cJSON *tuners=get(root,"tuners"), *standby=get(root,"standby");
        if (!is(get(root,"health"),"ok") || !cJSON_IsNumber(standby) ||
            standby->valuedouble!=1 || !is(get(get(root,"player"),"state"),"idle") ||
            !cJSON_IsNull(get(root,"game")) || !cJSON_IsArray(tuners) ||
            cJSON_GetArraySize(tuners)!=4) return 0;
        cJSON_ArrayForEach(e,tuners) if (!is(get(e,"state"),"idle")) return 0;
        return 1;
    }
    if (!strcmp(mode,"scan")) {
        cJSON *w=get(root,"weak_checking");
        return is(get(root,"stage"),"idle") &&
            (cJSON_IsFalse(w) || (cJSON_IsNumber(w) && w->valuedouble==0));
    }
    if (!strcmp(mode,"update"))
        return is(get(root,"state"),"idle") && cJSON_IsFalse(get(root,"install_requested"));
    cJSON *rows=get(root,"entries");
    int dvr=!strcmp(mode,"dvr");
    cJSON *count=get(root,dvr?"total":"totalCount");
    if (!cJSON_IsArray(rows) || !cJSON_IsNumber(count) ||
        count->valuedouble!=cJSON_GetArraySize(rows)) return 0;
    if (!dvr) return !strcmp(mode,"subs") && !rows->child;
    double now=time(NULL);
    if (now<1767225600) return 0;
    cJSON_ArrayForEach(e,rows) {
        cJSON *start=get(e,"start"), *pad=get(e,"start_real"), *end=get(e,"stop");
        if (!is(get(e,"sched_status"),"scheduled") || !cJSON_IsNumber(start) ||
            !cJSON_IsNumber(pad) || !cJSON_IsNumber(end) || end->valuedouble<=start->valuedouble ||
            start->valuedouble<=now+1800 || pad->valuedouble<=now+1800) return 0;
    }
    return 1;
}
int main(int argc,char **argv) {
    static char buf[1048577];
    size_t n=fread(buf,1,sizeof buf,stdin);
    if (argc!=2 || !n || n==sizeof buf || ferror(stdin) || memchr(buf,0,n)) return 2;
    cJSON *root=cJSON_ParseWithOpts(buf,NULL,1);
    int ok=cJSON_IsObject(root) && check(argv[1],root);
    cJSON_Delete(root);
    return !ok;
}
