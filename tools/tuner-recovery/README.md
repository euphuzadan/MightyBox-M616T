# Secondary tuner recovery

This optional helper targets an Alpine installation with a supervised secondary TVHeadend. It is independent of the main recorder. It expects a four-tuner DVB-T server with an IPv4 description URL supplied by --satip_xml and RTSP on 8554. The existing run16.sh owns the child process and its restart cycle. Keep these scripts, the executable and their parent directories writable only by root.

The preview does not include a supervisor or network configuration. The helper expects a root-owned directory containing run16.sh, supervisor.pid and child.pid. The supervisor must invoke /usr/local/bin/mightysat-tvh16 on loopback port 19981 and replace it after a graceful exit. The primary recorder uses port 9981 and the box status API uses port 9990. The helper reads the server URL from the secondary process at runtime. Keep site-specific scripts and configuration outside the repository.

Build from the repository root using the ARM hard-float Linux cross compiler.

```sh
cd tools/tuner-recovery
arm-linux-gnueabihf-gcc -static -Os -Wall -Werror -s -I../../freetvboxd/cjson idle.c ../../freetvboxd/cjson/cJSON.c -lm -o recovery-idle
```

Run sh test.sh in a private staging directory containing watch.sh and the target executable on ARM. The tests mock process signals and server actions. Install watch.sh and recovery-idle alongside run16.sh. Use an absolute script path with --check to verify readiness. Launch with --run once after the supervisor starts.

The watchdog checks every 60 seconds. It requires an explicit empty hardware list, reachable discovery and RTSP services, standby, an idle player and tuners, no scan or update, no subscriptions and no DVR events within 30 minutes. Missing or malformed safety data blocks action. After two eligible checks it requests rediscovery. After four it rechecks safety and signals only the identified secondary child. Its supervisor handles respawn. It allows two restart attempts per watchdog process with at least 30 minutes between them.

Create recovery.disabled alongside run16.sh to inhibit action. Read recovery.log and recovery.log.old for transitions. The watchdog does not repair failed network services, partial adapter loss or broken video on an enumerated tuner.
