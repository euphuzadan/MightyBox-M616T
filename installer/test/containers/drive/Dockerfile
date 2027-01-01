ARG BOX_SHELL=freetvbox-box-shell
FROM ubuntu:14.04 AS tools
RUN apt-get update && apt-get install -y --no-install-recommends xfsprogs
RUN mkdir /old && cp "$(readlink -f "$(command -v mkfs.xfs)")" /old/mkfs.xfs && /old/mkfs.xfs -V

FROM ${BOX_SHELL}
RUN sh /box-shell/host-tools.sh show && rm /bin/sh && ln -s dash /bin/sh \
  && PATH=/usr/sbin:/usr/bin:/sbin:/bin apt-get update \
  && PATH=/usr/sbin:/usr/bin:/sbin:/bin apt-get install -y --no-install-recommends \
    xfsprogs fdisk gdisk dmsetup ntfs-3g e2fsprogs exfatprogs btrfs-progs dosfstools tar \
  && ln -sf /box/bash /bin/sh
COPY --from=tools /old/mkfs.xfs /old/mkfs.xfs
RUN mkdir /new && ln -s /usr/sbin/mkfs.xfs /new/mkfs.xfs
