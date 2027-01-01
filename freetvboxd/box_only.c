#include <arpa/inet.h>
#include <string.h>
#include <sys/socket.h>
#include "agent_api.h"
#include "box_only.h"
#include "deleted_api.h"
#include "media_api.h"
#include "own_streams_api.h"
#include "tuner_sharing.h"

int box_only_path(const char *path) {
  static const char *const prefixes[] = {
    "/key/", "/overlay/", "/screenshot.bmp ", "/screenshot.bmp?", "/screenshot-video.bmp ",
    "/mux/", "/pair/",
    "/experiment/", "/timeshift/", "/developer", "/refresh/", "/audio", "/update/",
    "/outside-stream", "/schedule/", "/text ", "/power", "/settings", "/restart ",
    "/guide/update ", "/sleep-timer ", "/reminders", "/favourites ", "/watch ",
    "/status/check ", "/internet-speed ", "/channels/scan ", "/channels/tidy ", "/channels/weak/",
    "/channels/hidden ", "/parental/", "/parental ", "/kids-menu", "/tvheadend-login",
    DELETED_API_PREFIX, MEDIA_API_PREFIX, TUNER_SHARING_PATH, OWN_STREAMS_API_PREFIX,
    AGENT_API_PREFIX, AGENTS_API_PATH,
  };
  for (size_t i = 0; i < sizeof prefixes / sizeof prefixes[0]; i++) {
    if (!strncmp(path, prefixes[i], strlen(prefixes[i]))) return 1;
  }
  return 0;
}

int box_only_client(int client) {
  struct sockaddr_in peer = {0};
  struct sockaddr_in own = {0};
  socklen_t peer_size = sizeof peer;
  socklen_t own_size = sizeof own;
  if (getpeername(client, (struct sockaddr *)&peer, &peer_size)) return 0;
  if (getsockname(client, (struct sockaddr *)&own, &own_size)) return 0;
  return box_only_peer(&peer, &own);
}

int box_only_peer(const struct sockaddr_in *peer, const struct sockaddr_in *own) {
  if (peer->sin_family != AF_INET) return 0;
  if ((ntohl(peer->sin_addr.s_addr) >> 24) == 127) return 1;
  return peer->sin_addr.s_addr == own->sin_addr.s_addr;
}
