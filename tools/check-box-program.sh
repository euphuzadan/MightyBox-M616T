#!/bin/sh
set -eu
nm=${NM:-arm-linux-gnueabihf-nm}
too_new='@GLIBC_2\.(19|[2-9][0-9])|__isoc23'
from_compiler='__gmon_start__|_ITM_[A-Za-z]+|__cxa_finalize|_Jv_RegisterClasses|__gnu_Unwind_Find_exidx|__(de)?register_frame_info|_?__?environ'
for program in "$@"; do
  shared=$($nm -D --undefined-only "$program") && own=$($nm --undefined-only "$program") || {
    echo "ERROR: $nm can not read $program" >&2; exit 1; }
  open_names="$shared
$own"
  ! echo "$open_names" | grep -E "$too_new" || {
    echo "ERROR: $program uses a function newer than glibc 2.18" >&2; exit 1; }
  ! echo "$open_names" | grep -E ' [wv] ' | grep -vE " ($from_compiler)(@|\$)" || {
    echo "ERROR: $program has a weak function, which can be missing on the box with no error at the link" >&2; exit 1; }
done
