"""Private optional catalogue for MightyBox.

Run python3 scripts/import-catalog.py /path/to/authorised.zip from the repo.
Use only data you have permission to use. Keep the ZIP outside the repository.
The archive must contain System/Title.cht files for system names listed below.
Record the printed SHA256 with your source and licence. The importer does
not check permissions. Back up any prior generated header before rerunning.
Rebuild the UI with -DMIGHTYBOX_LOCAL_CATALOG to include the generated file.
Leave that flag unset for public builds. Never distribute private binaries.
"""
import re,zipfile,sys,collections,hashlib
from pathlib import Path
src=Path(sys.argv[1])
print(hashlib.sha256(src.read_bytes()).hexdigest())
systems={'Sega - Mega Drive - Genesis':1,'Nintendo - Nintendo Entertainment System':2,'Nintendo - Game Boy Advance':3,'Sony - PlayStation':4}
data=collections.defaultdict(dict)
def normal(k,title):
    title=re.sub(r' (?i:\(game genie\)|\(action replay\)|\(game ?shark(?: v\d+)?\)|\(game buster\)|\(xploder\)|\(code ?breaker\)|\(pro action replay\)|\(lock-on\))$','',title)
    return str(k)+re.sub('[^a-z0-9]','',title.lower())
with zipfile.ZipFile(src) as z:
 for f in z.infolist():
    if not f.filename.endswith('.cht') or f.file_size>4000000 or f.filename.count('/')!=1:continue
    system,name=f.filename.split('/')
    k=systems.get(system)
    if not k:continue
    key=normal(k,name[:-4])
    if not 2<len(key)<200:continue
    d={}
    for i,field,s in re.findall(r'(?im)^\s*cheat(\d+)_(code|desc)\s*=\s*"?([^"\r\n]+)',z.read(f).decode('utf8','replace')):
        d.setdefault(i,{})[field.lower()]=s.strip()
    for v in d.values():
        desc=re.sub(r'[^ -~]','',v.get('desc','')).strip()[:60]
        c=v.get('code','').upper()
        if not desc or re.search(r'(?i)master code|must be on|enable code',desc):continue
        if not re.fullmatch({1:'[ABCDEFGHJKLMNPRSTVWXYZ0-9]{4}-[ABCDEFGHJKLMNPRSTVWXYZ0-9]{4}',2:'[APZLGITYEOXUKSVN]{6}(?:[APZLGITYEOXUKSVN]{2})?',3:'[0-9A-F]{8}[+ ]?(?:[0-9A-F]{4}|[0-9A-F]{8})',4:'(?:80|30)[0-9A-F]{6}[+ ]?[0-9A-F]{4}'}[k],c):continue
        if k==1:
            n=0
            for a in c.replace('-',''): n=n*32+'ABCDEFGHJKLMNPRSTVWXYZ0123456789'.index(a)
            if n&1:continue
        c=re.sub('[+ ]','',c)
        data[key].setdefault(c,desc)
def quote(s):return '"'+s.replace(chr(92),chr(92)*2).replace('"',chr(92)+'"').replace('?','\\?')+'"'
if not data:
    sys.exit('No supported codes found')
dest=Path(__file__).resolve().parents[1]/'ui'/'catalog109.local.h'
with dest.open('w',encoding='ascii') as out:
    out.write('static const struct catalog_item {const char *code,*desc;} catalog_items[]={\n')
    idx=[];n=0
    for key in sorted(data):
        idx.append((key,n,len(data[key])))
        for code,desc in data[key].items():
            out.write('{'+quote(code)+','+quote(desc)+'},\n');n+=1
    out.write('};\nstatic const struct catalog_game {const char *key;unsigned start,count;} catalog_games[]={\n')
    for key,start,count in idx:out.write('{"%s",%d,%d},\n'%(key,start,count))
    out.write('};\n')
print(len(data),n,collections.Counter(k[0] for k in data))
