ARG BOX_SHELL=freetvbox-box-shell
FROM ${BOX_SHELL} AS box
FROM alpine:edge
RUN apk add -q --no-progress tvheadend ffmpeg nodejs
COPY --from=box /box /box
RUN ln -sf /box/bash /bin/sh
ENV PATH=/box:/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin
