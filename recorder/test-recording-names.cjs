// Run with node recorder/test-recording-names.cjs [compiler] [compiler options...]
const fs=require('node:fs');
const path=require('node:path');
const {execFileSync}=require('node:child_process');
const src=fs.readFileSync(path.join(__dirname,'patches/0020-mightybox-recording-names.patch'),'utf8').replaceAll('\r','');
const fn=src.split('\n').filter(line=>line.startsWith('+') && !line.startsWith('+++')).map(line=>line.slice(1)).join('\n').split('\n  char mighty_pattern')[0];
if (!fn.includes('mighty_recording_pattern(')) throw Error('Missing recording helper');
const dir=fs.mkdtempSync(path.join(require('node:os').tmpdir(),'mighty-names-'));
try {
fs.writeFileSync(path.join(dir,'test.c'),[
'#include <stdio.h>',
'#include <stdlib.h>',
'#include <string.h>',
'#include <assert.h>',
'typedef struct { unsigned s_num,e_num; } epg_episode_num_t;',
'typedef struct { epg_episode_num_t de_epnum; epg_episode_num_t *de_bcast; const char *de_subtitle; } dvr_entry_t;',
'#define lang_str_get(x,y) (x)',
'#define epg_broadcast_get_epnum(x,y) (*(y)=*(x))',
fn,
'#define DATE "$t - %Y-%m-%d$n.$x"',
'#define FULL "$t - S05E13 - %Y-%m-%d$n.$x"',
'int main(void){',
' char out[80]; epg_episode_num_t ep={5,13};',
' #define CHECK(s,e,b,t,want) assert(!strcmp(mighty_recording_pattern("$t$n.$x",&(dvr_entry_t){{s,e},b,t},out,sizeof(out)),want))',
' CHECK(5,13,NULL,"Episode 12 of Season 3",FULL);',
' CHECK(0,0,&ep,NULL,FULL); CHECK(0,0,NULL,NULL,DATE);',
' CHECK(0,0,NULL,"Episode 13 of Season 5",FULL); CHECK(5,0,NULL,"S05E13",FULL);',
' CHECK(0,0,NULL,"Episode 13 of Season 5 part 2",DATE); CHECK(1,0,&ep,NULL,DATE);',
' CHECK(0,12,NULL,"S05E13",DATE); CHECK(0,0,NULL,"S00E01",DATE);',
' CHECK(0,0,NULL,"S01E12345",DATE); CHECK(0,0,NULL,"North Cornwall",DATE);',
' CHECK(3,1,NULL,NULL,"$t - S03E01 - %Y-%m-%d$n.$x");',
' CHECK(2026,260,NULL,NULL,"$t - S2026E260 - %Y-%m-%d$n.$x");',
' assert(!strcmp(mighty_recording_pattern("$t/$t$n.$x",&(dvr_entry_t){0},out,sizeof(out)),"$t/$t$n.$x"));',
' puts("14 checks passed");return 0;}'].join('\n'));
const [cc='cc',...options]=process.argv.slice(2);
const exe=path.join(dir,process.platform==='win32'?'test.exe':'test');
execFileSync(cc,[...options,'-std=c11','-Wall','-Wextra','-Werror','test.c','-o',exe],{cwd:dir,stdio:'inherit'});
execFileSync(exe,[],{cwd:dir,stdio:'inherit'});
} finally {
  fs.rmSync(dir,{recursive:true,force:true});
}
