#!/bin/sh
[ "${FREETVBOX_TEST_CONTAINER:-}" = 1 ] || { echo "This script works only in its test container. Start it with the run.sh of its folder." >&2; exit 1; }
set -eu
here=/v/installer/test/containers/no-signal
command -v tvheadend > /dev/null || { sed -i 's/v3\.[0-9]*/edge/' /etc/apk/repositories &&
  apk add -q --no-progress tvheadend ffmpeg nodejs curl gcc musl-dev > /dev/null; }
cd /v
mkdir -p /rig /pretend /recordings /root/freetvbox /tmp/sda1 /home/hybroad/bin
sh tvh-test/weak-scan/build-driver.sh
sed '$d' boot-hook/boot.sh > /pretend/boot-functions.sh
echo undo_pending_install >> /pretend/boot-functions.sh
cp $here/set-boot-setting.sh /home/hybroad/bin/yuxing-utility.elf
printf '#!/bin/sh\necho reboot >> /pretend/reboots\n' > /pretend/reboot
chmod 755 /home/hybroad/bin/yuxing-utility.elf /pretend/reboot
ln -sf /pretend/reboot /sbin/reboot
[ -e /sbin/chroot ] || ln -s "$(command -v chroot)" /sbin/chroot
exec node --test --test-force-exit --test-concurrency=1 --test-reporter=spec --test-name-pattern="$ONLY" \
  ${SKIP:+--test-skip-pattern="$SKIP"} \
  /v/installer/test/containers/${FILE:-no-signal/no-signal.container.mjs}
