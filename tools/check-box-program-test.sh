#!/bin/sh
set -eu
check=$(cd "$(dirname "$0")" && pwd)/check-box-program.sh
work=$(mktemp -d)
cd "$work"

main() {
  build good 'int f(void) { return getpid(); }'
  build weak 'int not_there(void) __attribute__((weak)); int f(void) { return not_there ? not_there() : 0; }'
  build new 'int getentropy(void *, unsigned); int f(void) { char a[4]; return getentropy(a, 4); }'
  sh "$check" good.so || fail "a good program is refused"
  refuses weak "weak function"
  refuses new "newer than glibc 2.18"
  sh "$check" good.so weak.so 2> /dev/null && fail "only the first program is looked at"
  NM=no-such-nm sh "$check" good.so 2> /dev/null && fail "a missing nm passes"
  sh "$check" no-such-file 2> /dev/null && fail "a missing program passes"
  echo "check-box-program: all passed"
}

build() {
  echo "#include <unistd.h>
$2" > "$1.c"
  arm-linux-gnueabihf-gcc -shared -fPIC -w -o "$1.so" "$1.c"
}

refuses() {
  sh "$check" "$1.so" > out 2>&1 && fail "$1 passes"
  grep -q "$2" out || fail "$1 is refused for another reason"
}

fail() {
  echo "check-box-program: $1" >&2
  exit 1
}

main
