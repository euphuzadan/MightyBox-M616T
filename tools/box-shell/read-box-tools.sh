#!/bin/sh
main() {
  title path "$PATH"
  for folder in /bin /sbin /usr/bin /usr/sbin /usr/local/bin /home/hybroad/bin; do
    title folder $folder
    ls -l $folder 2>&1
  done
  title shell "$(readlink /bin/sh 2>&1)"
  help 2>&1
  probes | while IFS= read -r line; do
    title probe "$line"
    sh -c "$line" 2>&1 < /dev/null | head -n 15
  done
  title end
}

title() { echo "=== $*"; }

probes() {
  cat <<'END'
printf '1 b\n10 a\n2 c\n' | sort -k1,1n
printf 'a 2\nb 1\n' | sort -k2,2n
printf 'abcdef' | head -c 3
printf 'a\nb\nc\n' | head -1
printf 'a\nb\nc\n' | tail -1
printf 'abcdef' | tail -c 2
printf 'a\nb\n' | tail -n +2
printf 'ab\n' | od -An -tx1
printf 'ab\n' | od -v -b
printf 'ab\n' | grep -aE 'a|c'
printf 'ab\nac\n' | grep -c a
printf 'ab\n' | sed -E 's/(a)/\1x/'
printf 'aB\n' | tr '[:upper:]' '[:lower:]'
printf 'aB\n' | tr 'A-Z' 'a-z'
printf 'a b\n' | awk '{ print toupper($1), length($2), substr("abc", 2), index("abc", "c") }'
printf 'a b' | xargs -n 1 echo
printf 'a b' | xargs -I{} echo {}
x=abcabc; echo ${x//b/-} ${x/b/-} ${x:1:2} ${x#a} ${x%c}
[[ a = a ]] && echo yes
[ 2 -gt 1 -a 1 -gt 0 ] && echo yes
[ /bin -nt /nothing ] && echo yes
echo $((0x1f)) $((7 % 4))
echo -e 'a\tb'
printf 'a\n' | { read -r -t 1 x; echo $x; }
printf 'abc' | { read -r -n 1 x; echo $x; }
set -o pipefail; echo $?
cd /usr/bin && pwd -P
type ls timeout ps nohup iptables comm diff ionice flock mountpoint uptime
find /bin -maxdepth 0
find /etc/version -depth
find /etc/version -size +0
find /etc/version \( -name version -o -name x \)
find /etc/version ! -name x
readlink -f /bin/sh
stat -c %s /etc/version
date -u +%Y
date -r /etc/version +%Y
date -d @0 -u +%Y
ps -ef | head -3
ps | head -3
timeout 1 true; echo $?
iptables -L INPUT -n
seq 1 2
sleep 0.1; echo $?
usleep 1; echo $?
kill -0 $$; echo $?
ls -ln /etc/version
df -k /root
df -P /root
du -sk /etc
uname -rv
hostname
cmp -s /etc/version /etc/version; echo $?
md5sum /etc/version
dd if=/etc/version bs=1 count=1 conv=notrunc of=/dev/null
END
}

main
