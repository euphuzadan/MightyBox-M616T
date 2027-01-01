FROM ubuntu:14.04 AS build
RUN apt-get update && apt-get install -y --no-install-recommends gcc libc6-dev make bzip2 curl ca-certificates
RUN curl -fsSL -o /busybox.tar.bz2 https://busybox.net/downloads/busybox-1.21.1.tar.bz2 \
  && echo "cd5be0912ec856110ae12c76c3ec9cd5cba1df45b5a9da2b095b8284d1481303  /busybox.tar.bz2" | sha256sum -c \
  && tar xjf /busybox.tar.bz2 && cp -R /busybox-1.21.1 /all-options
RUN cd /all-options && make defconfig > /dev/null \
  && sed -i -e 's/.*CONFIG_STATIC[ =].*/CONFIG_STATIC=y/' -e 's/^CONFIG_FEATURE_MOUNT_NFS=y/# CONFIG_FEATURE_MOUNT_NFS is not set/' \
    -e 's/^CONFIG_INETD=y/# CONFIG_INETD is not set/' .config \
  && (yes '' | make oldconfig > /dev/null) && make -j4 > /make.log 2>&1 || { tail -30 /make.log; exit 1; }
COPY busybox.config /busybox-1.21.1/.config
RUN cd /busybox-1.21.1 && (yes '' | make oldconfig > /dev/null) \
  && make -j4 > /make.log 2>&1 || { tail -30 /make.log; exit 1; }
COPY box-busybox-usage.txt compare-usage.sh /
RUN sh /compare-usage.sh /busybox-1.21.1/busybox /box-busybox-usage.txt
RUN curl -fsSL -o /bash.tar.gz https://ftp.gnu.org/gnu/bash/bash-3.2.tar.gz \
  && echo "26c99025b59e30779300b68adb764f824974d267a4d7cc1b347d14a2393f9fb4  /bash.tar.gz" | sha256sum -c \
  && tar xzf /bash.tar.gz && cd /bash-3.2 \
  && ./configure --build=arm-unknown-linux-gnu --enable-static-link --without-bash-malloc --disable-nls > /make.log 2>&1 \
  && make -j4 >> /make.log 2>&1 || { tail -30 /make.log; exit 1; }
COPY cut-power.c /cut-power.c
RUN gcc -std=gnu99 -Wall -Wextra -Werror -O2 -static -o /cut-power /cut-power.c

FROM node:22-bookworm-slim
COPY --from=build /busybox-1.21.1/busybox /box/busybox
COPY --from=build /bash-3.2/bash /box/bash
COPY --from=build /all-options/busybox /host-tools/busybox
COPY --from=build /cut-power /usr/local/bin/cut-power
COPY box-programs.txt host-tools.sh /box-shell/
RUN sh /box-shell/host-tools.sh hide \
  && for name in $(/box/busybox --list); do [ "$name" = busybox ] || /box/busybox ln -s busybox "/box/$name"; done \
  && ln -s /host-tools/ps /box/ps && ln -s bash /box/sh && ln -sf /box/bash /bin/sh
ENV PATH=/box:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
