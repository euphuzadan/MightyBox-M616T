#!/bin/sh
set -eu
processors=$(getconf _NPROCESSORS_ONLN)
LC_ALL=C uptime | sed 's/.*load averages*: *//' |
  awk -v processors="$processors" '{ free = processors - $1; print (free > 0 ? int(free) : 0) }'
