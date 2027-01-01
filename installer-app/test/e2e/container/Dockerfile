FROM node:24-bookworm-slim
RUN apt-get update && apt-get install -y --no-install-recommends ca-certificates xvfb xauth dbus \
  libgtk-3-0 libnss3 libasound2 libgbm1 libxss1 libxtst6 libnotify4 libsecret-1-0 libdrm2 \
  libatspi2.0-0 fonts-liberation libgl1-mesa-dri libegl-mesa0 libgles2 libegl1 && rm -rf /var/lib/apt/lists/*
WORKDIR /app
COPY package.json package-lock.json ./
RUN npm ci --no-audit --no-fund && node node_modules/electron/install.js && chown node /app
