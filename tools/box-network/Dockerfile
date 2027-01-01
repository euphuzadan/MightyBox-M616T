ARG BOX_SHELL=freetvbox-box-shell
FROM ${BOX_SHELL} AS box
FROM alpine:3
RUN apk add --no-cache iproute2 gcc musl-dev linux-headers
COPY --from=box /box /box
COPY --from=box /box-shell /box-shell
COPY --from=box /host-tools/busybox /host-tools/busybox
COPY --from=box /host-tools/busybox /usr/sbin/udhcpd
RUN rm /box/ip && sh /box-shell/host-tools.sh hide udhcpd gcc as 'ld*' && ln -sf /box/bash /bin/sh
