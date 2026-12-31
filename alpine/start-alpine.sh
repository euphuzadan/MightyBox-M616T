#!/bin/sh
root=/tmp/sda1/freetvbox/alpine
[ -x $root/usr/bin/tvheadend ] || { echo "STOP: Alpine missing"; exit 1; }
mounted() { grep -q " $1 " /proc/mounts; }
mounted $root/proc || mount -t proc proc $root/proc
mounted $root/sys || mount -t sysfs sys $root/sys
mounted $root/dev || mount -o bind /dev $root/dev
mounted $root/dev/pts || mount -o bind /dev/pts $root/dev/pts
mkdir -p $root/host
mounted $root/host || mount -o rbind / $root/host
host_shell=$root/usr/bin/host-shell
host_path=/sbin:/usr/sbin:/bin:/usr/bin:/home/hybroad/bin
host_libraries=/lib:/usr/lib:/home/hybroad/lib
cp /etc/resolv.conf $root/etc/resolv.conf 2>/dev/null
hostname > $root/etc/hostname 2>/dev/null
in_alpine() { chroot $root /usr/bin/env -i PATH=/usr/sbin:/usr/bin:/sbin:/bin HOME=/root TZ="$(cat $root/etc/timezone 2>/dev/null || echo UTC)" "$@"; }
ssh_log=/tmp/freetvbox-ssh.log
ssh_tries=3
ssh_stop_seconds=5
host_shell_seconds=10
second_port=9922
second_port_file=${root%/alpine}/ssh-second-port
host_shell_works() { in_alpine timeout $host_shell_seconds host-shell -c true < /dev/null > /dev/null 2>&1; }
use_plain_host_shell() {
  printf '#!/bin/sh\nexec /usr/bin/env -i PATH=%s LD_LIBRARY_PATH=%s HOME=/ TERM=${TERM:-vt100} /usr/sbin/chroot /host /bin/sh "$@"\n' $host_path $host_libraries > $host_shell
}
write_host_shell() {
  printf '#!/bin/sh\nexec chroot /host /bin/busybox env -i PATH=%s LD_LIBRARY_PATH=%s HOME=/ TERM=${TERM:-vt100} /bin/sh -l "$@"\n' $host_path $host_libraries > $host_shell
  chmod 755 $host_shell
}
check_host_shell() {
  write_host_shell
  host_shell_works && return 0
  use_plain_host_shell
  host_shell_works && { echo "SSH commands on the box use the plain shell"; return 0; }
  echo "SSH commands on the box do not work"
}
ssh_sockets() {
  awk -v port=":$(printf '%04X' $1)" 'substr($2, length($2) - 4) == port && $4 == "0A" { print $10 }' \
    /proc/net/tcp /proc/net/tcp6 2> /dev/null
}
ssh_listeners() {
  local sockets=" $(ssh_sockets ${1:-22} | tr '\n' ' ')"
  [ "$sockets" = " " ] && return 0
  ls -l /proc/[0-9]*/fd 2> /dev/null | awk -v sockets="$sockets" '
    /^\/proc\// { split($0, part, "/"); pid = part[3]; next }
    match($0, /socket:\[[0-9]+\]/) {
      if (index(sockets, " " substr($0, RSTART + 8, RLENGTH - 9) " ") && !seen[pid]++) print pid
    }'
}
is_our_ssh() { [ -x /proc/$1/root/usr/bin/host-shell ]; }
ssh_owner() { is_our_ssh $1 && echo freetvbox || echo box; }
program_name() { cat /proc/$1/comm 2> /dev/null; }
ssh_is_ready() {
  local pid listeners="$(ssh_listeners)"
  [ -n "$listeners" ] || return 1
  for pid in $listeners; do is_our_ssh $pid || return 1; done
}
is_listening() { ssh_listeners | grep -q "^$1\$"; }
stop_listener() {
  local pid=$1 name="$(program_name $1)" waited=0
  case "$name" in dropbear*) ;; *) echo "SSH port 22 is used by ${name:-an unknown program}"; return 1 ;; esac
  kill $pid 2> /dev/null
  while is_listening $pid; do
    [ $waited -lt $ssh_stop_seconds ] || { kill -9 $pid 2> /dev/null; break; }
    sleep 1
    waited=$((waited + 1))
  done
}
free_ssh_port() {
  local pid owner
  for pid in $(ssh_listeners); do
    owner=$(ssh_owner $pid)
    stop_listener $pid || return 1
    echo "SSH stopped the $owner dropbear on port 22"
  done
}
start_ssh() {
  local tries=0
  while ! ssh_is_ready; do
    [ $tries -lt $ssh_tries ] || { echo "SSH not started: $(tail -n 1 $ssh_log 2> /dev/null)"; return 1; }
    tries=$((tries + 1))
    free_ssh_port || return 1
    in_alpine /usr/sbin/dropbear -R -s -g -p 22 "$@" < /dev/null >> $ssh_log 2>&1
  done
  echo "SSH ready"
}
allow_our_keys() {
  chown 0:0 $root/root $root/root/.ssh $root/root/.ssh/authorized_keys
  chmod go-w $root/root
  chmod 700 $root/root/.ssh
  chmod 600 $root/root/.ssh/authorized_keys
}
repair_ssh() {
  : > $ssh_log
  allow_our_keys
  free_ssh_port && start_ssh -E
}
second_ssh_is_ready() {
  local pid
  for pid in $(ssh_listeners $second_port); do is_our_ssh $pid && return 0; done
  return 1
}
start_second_ssh() {
  [ -f $second_port_file ] || return 0
  second_ssh_is_ready ||
    in_alpine /usr/sbin/dropbear -R -s -g -p $second_port < /dev/null >> $ssh_log 2>&1
  second_ssh_is_ready && echo "SSH second port ready" || echo "SSH second port not ready"
}
open_second_port() {
  : > $second_port_file
  sync
  start_second_ssh
}
close_second_port() {
  local pid
  rm -f $second_port_file
  sync
  for pid in $(ssh_listeners $second_port); do is_our_ssh $pid && kill $pid; done
  echo "SSH second port closed"
}
plain_arguments() {
  local word previous= line=
  set -f
  for word in $(tr '\000' ' ' < /proc/$1/cmdline 2> /dev/null); do
    line="$line${line:+ }$(plain_argument "$word" "$previous" "$line")"
    previous=$word
  done
  set +f
  echo "$line"
}
plain_argument() {
  [ -n "$3" ] || { printf '%s' "$1"; return 0; }
  case "$2 $1" in *" "-[A-Za-z] | "-p "[0-9]*) printf '%s' "$1" ;; *) printf '...' ;; esac
}
ssh_processes() {
  local folder pid
  for folder in $(grep -l '^dropbear' /proc/[0-9]*/comm 2> /dev/null); do
    pid=${folder#/proc/}
    pid=${pid%/comm}
    echo "PROCESS $(ssh_owner $pid) $(plain_arguments $pid)"
  done
}
ssh_state() {
  local pid
  for pid in $(ssh_listeners); do echo "LISTENS $(ssh_owner $pid) $(program_name $pid)"; done
  ssh_processes
  ls -l /sbin/dropbear /usr/sbin/dropbear 2>&1 | sed 's/^/FILE /'
  echo "BANNER $(in_alpine sh -c 'sleep 1 | timeout 5 nc 127.0.0.1 22 2> /dev/null' | head -n 1 | tr -cd ' -~' | cut -c 1-60)"
  in_alpine timeout $host_shell_seconds host-shell -c true < /dev/null 2>&1 | head -n 3 | sed 's/^/HOST_SHELL /'
  host_shell_works && echo "HOST_SHELL works" || echo "HOST_SHELL fails"
  ls -ldn $root/root $root/root/.ssh $root/root/.ssh/authorized_keys 2>&1 | sed 's/^/KEYS /'
  iptables -L INPUT -n 2> /dev/null | grep -E 'policy|dpt:22' | sed 's/^/RULE /'
  tail -n 20 $ssh_log 2> /dev/null | sed -e 's/ key [^ ]*:[^ ]*/ key .../' -e 's/ fingerprint .*/ fingerprint .../' -e 's/ from .*/ from .../' -e 's/^/LOG /'
}
case "$1" in
  ssh-repair) check_host_shell; repair_ssh; exit ;;
  ssh-state) ssh_state; exit 0 ;;
  ssh-open-second-port) open_second_port; exit 0 ;;
  ssh-close-second-port) close_second_port; exit 0 ;;
esac
check_host_shell
start_ssh
start_second_ssh
install_loopback_entry() {
  cat > $root/usr/sbin/tvheadend-loopback-entry <<'LOOPBACK'
#!/bin/sh
folder=${1:-/var/lib/tvheadend}/accesscontrol
mkdir -p $folder
for file in $folder/*; do
  [ -f "$file" ] || continue
  grep -q '"username": *"\*"' "$file" && grep -q '"prefix": *"127\.0\.0\.0/8"' "$file" &&
    grep -q '"admin": *true' "$file" && grep -q '"enabled": *true' "$file" && exit 0
done
name=$(head -c 16 /dev/urandom | od -An -tx1 | tr -d ' \n')
cat > $folder/.$name.new <<'JSON'
{
	"enabled": true,
	"username": "*",
	"prefix": "127.0.0.0/8",
	"change": ["change_rights"],
	"streaming": ["basic", "advanced", "htsp"],
	"dvr": ["basic", "htsp", "all", "all_rw", "failed"],
	"webui": true,
	"admin": true,
	"comment": "Loopback only (box startup scripts)"
}
JSON
mv $folder/.$name.new $folder/$name
echo "TVHEADEND_LOOPBACK_ENTRY_WRITTEN $name"
LOOPBACK
  chmod 755 $root/usr/sbin/tvheadend-loopback-entry
}
install_tvheadend_program() {
  cat > $root/usr/sbin/tvheadend-program <<'PROGRAM'
#!/bin/sh
own=${FREETVBOX_RECORDER:-/host/tmp/sda1/freetvbox/freetvbox-recorder}
run=${FREETVBOX_WATCHDOG_RUN:-/host/tmp/freetvbox-watchdog}
named=${FREETVBOX_RECORDER_LINK:-/usr/libexec/freetvbox/tvheadend}
stock=${FREETVBOX_STOCK_RECORDER:-/usr/bin/tvheadend}
uptime_file=${FREETVBOX_UPTIME:-/proc/uptime}
choices=/var/lib/tvheadend/program.log
quick_exit_seconds=120
crash_limit=3
version_seconds=20

number_in() {
  value=$(cat $1 2> /dev/null)
  case "$value" in '' | *[!0-9]*) echo 0 ;; *) echo $value ;; esac
}
count_quick_crashes() {
  up=$(cut -d. -f1 $uptime_file)
  crashes=$(number_in $run/recorder.crashes)
  if [ -f $run/tvheadend.exit ]; then
    ran=$((up - $(number_in $run/recorder.started)))
    if [ "$(number_in $run/tvheadend.exit)" = 0 ] || [ $ran -ge $quick_exit_seconds ]; then crashes=0
    else crashes=$((crashes + 1))
    fi
    rm -f $run/tvheadend.exit
  fi
  echo $crashes > $run/recorder.crashes
  echo $up > $run/recorder.started
}
use() {
  mkdir -p ${choices%/*}
  [ "$(tail -n 1 $choices 2> /dev/null | cut -d' ' -f3-)" = "$2" ] ||
    echo "$(date '+%F %T') $2" >> $choices
  echo "$1"
  exit 0
}

mkdir -p $run
[ -f $own ] || use $stock "Alpine's program: no $own"
[ -f $run/recorder.off ] && use $stock "Alpine's program: $crash_limit quick crashes"
count_quick_crashes
if [ $crashes -ge $crash_limit ]; then
  : > $run/recorder.off
  use $stock "Alpine's program: $crash_limit quick crashes"
fi
mkdir -p ${named%/*} && ln -sfn $own $named
timeout $version_seconds $named --version > /dev/null 2>&1 ||
  use $stock "Alpine's program: $own does not start"
use $named "$own"
PROGRAM
  chmod 755 $root/usr/sbin/tvheadend-program
}
install_supervisor() {
  cat > $root/usr/sbin/tvheadend-supervise <<'SUPERVISOR'
#!/bin/sh
log=/var/lib/tvheadend/exits.log
debug_marker=/host/tmp/sda1/freetvbox/tvheadend-debug.enabled
last_exit=/host/tmp/freetvbox-watchdog/tvheadend.exit
while true; do
  /usr/sbin/tvheadend-loopback-entry /var/lib/tvheadend >> $log 2>&1
  debug_flags="--debug -all"
  [ -f $debug_marker ] && debug_flags=
  $(/usr/sbin/tvheadend-program) -u root -g root -c /var/lib/tvheadend \
    -l /var/lib/tvheadend/tvheadend.log $debug_flags --http_port 9981 --htsp_port 9982 > /dev/null 2>&1
  code=$?
  echo $code > $last_exit
  echo "$(date '+%F %T') tvheadend exited with $code" >> $log
  sleep 3
done
SUPERVISOR
  chmod 755 $root/usr/sbin/tvheadend-supervise
}
install_tvheadend_runner() {
  cat > $root/usr/sbin/tvheadend-run <<'RUNNER'
#!/bin/sh
debug_marker=/host/tmp/sda1/freetvbox/tvheadend-debug.enabled
debug_flags="--debug -all"
[ -f $debug_marker ] && debug_flags=
/usr/sbin/tvheadend-loopback-entry /var/lib/tvheadend
exec $(/usr/sbin/tvheadend-program) -u root -g root -c /var/lib/tvheadend -l /var/lib/tvheadend/tvheadend.log \
  $debug_flags --http_port 9981 --htsp_port 9982
RUNNER
  chmod 755 $root/usr/sbin/tvheadend-run
}
watched() { [ -f $data/watchdog.sh ] && [ ! -f $data/watchdog.disabled ]; }
alpine_zone() { cat $root/etc/timezone 2>/dev/null || echo UTC; }
start_tvheadend() {
  in_alpine pgrep -f tvheadend-supervise > /dev/null && return 0
  install_loopback_entry
  install_tvheadend_program
  if watched; then
    install_tvheadend_runner
    echo "TVHEADEND PID=$(sh $data/watchdog.sh start tvheadend /dev/null chroot $root \
      /usr/bin/env -i PATH=/usr/sbin:/usr/bin:/sbin:/bin HOME=/root TZ="$(alpine_zone)" \
      /bin/sh /usr/sbin/tvheadend-run) WATCHDOG"
    return 0
  fi
  install_supervisor
  in_alpine setsid /usr/sbin/tvheadend-supervise < /dev/null > /dev/null 2>&1 &
}
restart_tvheadend() {
  mkdir -p /tmp/freetvbox-watchdog
  cut -d. -f1 /proc/uptime > /tmp/freetvbox-watchdog/tvheadend.clock-restart
  in_alpine pkill -x tvheadend
  sleep 5
}
configure_dlna() {
  [ -x $root/usr/sbin/minidlnad ] || return 1
  mkdir -p $root/var/lib/minidlna $root/var/log
  cat > $root/etc/minidlna.base.conf <<'DLNA'
media_dir=V,/var/lib/freetvbox-shared
wide_links=yes
model_name=MightyBox M616T
db_dir=/var/lib/minidlna
log_dir=/var/log
port=8200
inotify=yes
notify_interval=300
root_container=B
strict_dlna=no
DLNA
  cat > $root/usr/sbin/dlna-supervise <<'SUPERVISOR'
#!/bin/sh
off_marker=/host/tmp/sda1/freetvbox/dlna-disabled
paused_marker=/host/tmp/sda1/freetvbox/dlna-parental
name_file=/host/tmp/sda1/freetvbox/dlna-name
hidden_file=/host/tmp/sda1/freetvbox/dlna-hidden
shared=/var/lib/freetvbox-shared
lists=/run/freetvbox-shared
sync_every=60
seconds_since_sync=0
without_hidden() {
  if [ -s $lists/hidden ]; then grep -Fxv -f $lists/hidden; else cat; fi
}
recordings_shown() {
  find /recordings -type f "$@" | without_hidden | sort
}
link_of() {
  case "$1" in
    $shared/*) printf '%s' "$1" ;;
    /recordings/Imported/*) printf '%s' "$shared${1#/recordings}" ;;
    *) printf '%s' "$shared/Recordings${1#/recordings}" ;;
  esac
}
recordings_linked() {
  find $shared -type l | sed -e "s|^$shared/Recordings/|/recordings/|" \
    -e "s|^$shared/Imported/|/recordings/Imported/|" | sort
}
sync_shared() {
  mkdir -p $shared $lists
  cat $hidden_file > $lists/hidden 2> /dev/null || : > $lists/hidden
  recordings_linked > $lists/linked
  recordings_shown > $lists/present
  recordings_shown -mmin +1 > $lists/settled
  comm -23 $lists/linked $lists/present | while IFS= read -r path; do
    link=$(link_of "$path")
    rm -f "$link"
    folder=$(dirname "$link")
    [ "$folder" = $shared ] || rmdir "$folder" 2> /dev/null
  done
  comm -13 $lists/linked $lists/settled | while IFS= read -r path; do
    link=$(link_of "$path")
    mkdir -p "$(dirname "$link")"
    ln -s "$path" "$link"
  done
  seconds_since_sync=0
}
sync_shared_when_due() {
  seconds_since_sync=$((seconds_since_sync + 1))
  [ $seconds_since_sync -ge $sync_every ] || ! cmp -s $hidden_file $lists/hidden || return 0
  [ $seconds_since_sync -lt $sync_every ] && [ ! -f $hidden_file ] && return 0
  sync_shared
}
shared_videos() {
  find $shared -type l -name '*.ts' | sort
}
listed_videos() {
  wget -q -T 5 -O - http://127.0.0.1:8200/ 2> /dev/null |
    sed -n 's|.*<td>Video files</td><td>\([0-9]*\)</td>.*|\1|p'
}
video_missed() {
  [ $seconds_since_sync = 0 ] || return 1
  shared_now=$(shared_videos)
  settled=$([ "$shared_now" = "$shared_last" ] && echo yes)
  shared_last=$shared_now
  [ -n "$settled" ] && [ "$shared_now" != "$rescanned_for" ] || return 1
  listed=$(listed_videos)
  [ -n "$listed" ] && [ "$listed" -lt "$(printf '%s' "$shared_now" | grep -c .)" ] || return 1
  ! streaming
}
wanted_name() {
  name=
  [ -f $name_file ] && IFS= read -r name < $name_file
  printf '%s' "${name:-MightyBox}"
}
write_config() {
  { cat /etc/minidlna.base.conf; printf 'friendly_name=%s\n' "$1"; } > /etc/minidlna.conf.new
  mv /etc/minidlna.conf.new /etc/minidlna.conf
}
sharing_off() {
  [ -f $off_marker ] || [ -f $paused_marker ]
}
streaming() {
  awk '$2 ~ /:2008$/ && $4 == "01" { found = 1 } END { exit !found }' /proc/net/tcp /proc/net/tcp6 \
    2> /dev/null
}
shared_last=
rescanned_for=
rescan=
while true; do
  if sharing_off; then
    sleep 2
    continue
  fi
  running_name=$(wanted_name)
  write_config "$running_name"
  sync_shared
  /usr/sbin/minidlnad -S $rescan -f /etc/minidlna.conf -P /run/minidlna.pid > /dev/null 2>&1 &
  child=$!
  renamed=
  rescan=
  while kill -0 $child 2> /dev/null; do
    sharing_off && kill $child
    sync_shared_when_due
    if video_missed; then
      rescanned_for=$shared_now
      rescan=-r
      kill $child
    fi
    if [ "$(wanted_name)" != "$running_name" ] && ! streaming; then
      renamed=1
      kill $child
    fi
    sleep 1
  done
  wait $child
  status=$?
  sharing_off || [ -n "$renamed$rescan" ] ||
    echo "$(date '+%F %T') minidlnad exited with $status" >> /var/lib/minidlna/exits.log
  [ -n "$renamed$rescan" ] || sleep 2
done
SUPERVISOR
  chmod 755 $root/usr/sbin/dlna-supervise
}
start_dlna() {
  [ -f /tmp/sda1/freetvbox/dlna-disabled ] && echo "DLNA switched off in Settings"
  in_alpine pgrep -f dlna-supervise > /dev/null && return 0
  configure_dlna || { echo "DLNA not installed"; return 0; }
  mkdir -p $root/run
  in_alpine setsid /usr/sbin/dlna-supervise < /dev/null > /dev/null 2>&1 &
  echo "DLNA_STARTED"
}
data=/tmp/sda1/freetvbox
saved_clock=$data/clock.saved
synced_marker=/tmp/freetvbox-clock-synced
restored_marker=/tmp/freetvbox-clock-restored
clock_floor=1577836800
step_seconds=5
restart_jump_seconds=120
ntp_seconds=4
route_wait_seconds=3
broadcast_stream_seconds=20
watch_seconds=2
network_retry_seconds=10
clock_is_set() { [ "$(date +%s)" -ge $clock_floor ]; }
clock_synced() { [ -f $synced_marker ]; }
clock_offset() { echo $(($(date +%s) - $(cut -d. -f1 /proc/uptime))); }
absolute() { echo "${1#-}"; }
uptime_text() { cut -d' ' -f1 /proc/uptime; }
has_default_route() { ip route 2>/dev/null | grep -q '^default'; }
ethernet_linked() { [ "$(cat /sys/class/net/eth0/carrier 2>/dev/null)" = 1 ]; }
note_clock_state() {
  clock_is_set && [ ! -f $restored_marker ] && : > $synced_marker
  return 0
}
save_clock() {
  date +%s > $saved_clock.new && sync && mv $saved_clock.new $saved_clock
}
mark_synced() {
  : > $synced_marker
  save_clock
}
restore_saved_clock() {
  clock_is_set && return 0
  local saved=$(cat $saved_clock 2>/dev/null)
  case "$saved" in ''|*[!0-9]*) echo "CLOCK no saved time"; return 0 ;; esac
  [ "$saved" -ge $clock_floor ] || { echo "CLOCK saved time $saved too old"; return 0; }
  in_alpine date -u -s "@$saved" > /dev/null || { echo "CLOCK restore failed"; return 0; }
  : > $restored_marker
  echo "CLOCK restored $(date -u '+%F %T') UTC from saved time"
}
wait_for_route() {
  local tries=$route_wait_seconds
  while [ $tries -gt 0 ]; do
    has_default_route && return 0
    tries=$((tries - 1))
    sleep 1
  done
  has_default_route
}
network_time_once() {
  cp /etc/resolv.conf $root/etc/resolv.conf 2>/dev/null
  in_alpine busybox timeout $ntp_seconds busybox ntpd -n -q -p pool.ntp.org > /dev/null 2>&1 &&
    clock_is_set
}
sync_clock_from_network() {
  ethernet_linked && wait_for_route || has_default_route || return 1
  local before=$(clock_offset)
  network_time_once || { echo "CLOCK network time not available"; return 1; }
  echo "CLOCK source=network jump=$(($(clock_offset) - before))s restart=no uptime=$(uptime_text)"
  mark_synced
}
wait_for_tvheadend() {
  in_alpine sh -c '
    for i in $(seq 1 60); do curl -s -o /dev/null http://127.0.0.1:9981/api/serverinfo && exit 0; sleep 1; done
    exit 1
  '
}
stream_first_mux() {
  in_alpine sh -c '
    mux=$(curl -s "http://127.0.0.1:9981/api/mpegts/mux/grid?limit=1" | grep -o "\"uuid\":\"[0-9a-f]*\"" | head -1 | cut -d\" -f4)
    [ -n "$mux" ] && curl -s -o /dev/null --max-time '$broadcast_stream_seconds' "http://127.0.0.1:9981/stream/mux/$mux"
  ' &
}
settle_clock_jump() {
  local was_set=$1 jump=$2 source=$3
  if [ $was_set = 1 ] && [ "$(absolute $jump)" -le $restart_jump_seconds ]; then
    echo "CLOCK source=$source jump=${jump}s restart=no uptime=$(uptime_text)"
  else
    echo "CLOCK source=$source jump=${jump}s restart=yes uptime=$(uptime_text)"
    restart_tvheadend && echo "TVHEADEND_RESTARTED_AFTER_CLOCK_SYNC uptime=$(uptime_text)"
  fi
  mark_synced
}
watch_clock_until_synced() {
  local was_set=$1 before=$2 since_network=0
  wait_for_tvheadend && stream_first_mux
  while :; do
    local jump=$(($(clock_offset) - before))
    [ "$(absolute $jump)" -gt $step_seconds ] && { settle_clock_jump $was_set $jump broadcast; return; }
    sleep $watch_seconds
    since_network=$((since_network + watch_seconds))
    [ $since_network -ge $network_retry_seconds ] && has_default_route || continue
    since_network=0
    network_time_once || continue
    settle_clock_jump $was_set $(($(clock_offset) - before)) network
    return
  done
}
start_clock_watch() {
  echo "CLOCK not synced yet, watching for broadcast or network time"
  watch_clock_until_synced $1 $2 < /dev/null &
}
note_clock_state
restore_saved_clock
clock_synced || sync_clock_from_network
clock_was_set=0
clock_is_set && clock_was_set=1
clock_offset_at_start=$(clock_offset)
start_tvheadend
start_dlna
echo "ALPINE_STARTED"
clock_synced || start_clock_watch $clock_was_set $clock_offset_at_start
