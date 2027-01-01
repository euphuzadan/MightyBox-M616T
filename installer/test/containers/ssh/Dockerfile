ARG BOX_SHELL=freetvbox-box-shell
FROM --platform=$BUILDPLATFORM alpine:3.22 AS alpine
RUN apk add --no-cache dropbear openssh-sftp-server curl

FROM ${BOX_SHELL}
RUN sh /box-shell/host-tools.sh show && export PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin && apt-get update \
  && apt-get install -y --no-install-recommends dropbear-bin iptables && rm -rf /var/lib/apt/lists/* \
  && sh /box-shell/host-tools.sh hide 'dropbear*' '*tables*'
COPY --from=alpine / /alpine-image
RUN mv /usr/sbin/dropbear /factory-dropbear && mkdir -p /etc/dropbear && ln -sf /box/busybox /bin/busybox
