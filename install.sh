#!/bin/sh
set -eu

DEFAULT_COMMAND=install
FREETVBOX_RELEASES_OVERRIDE="${FREETVBOX_RELEASES:-}"
FREETVBOX_RELEASES="${FREETVBOX_RELEASES:-https://github.com/euphuzadan/MightyBox-M616T/releases}"
FREETVBOX_VERSION="${FREETVBOX_VERSION:-}"
SUMS_ASSET="freetvbox-installer-SHA256SUMS.txt"
SIGNATURE_ASSET="$SUMS_ASSET.sig"
SCRIPT_ASSET="install.sh"
PROGRAM_NAME="freetvbox-installer"
OLDEST_MACOS=13
OLDEST_GLIBC_MINOR=25
INSTALLER_KEY=''

use_colour() { [ -t 1 ] && [ -z "${NO_COLOR:-}" ] && [ "${TERM:-dumb}" != "dumb" ]; }

setup_colour() {
  BOLD="" DIM="" GREEN="" RED="" RESET=""
  use_colour || return 0
  BOLD="$(printf '\033[1m')" DIM="$(printf '\033[2m')" GREEN="$(printf '\033[32m')"
  RED="$(printf '\033[31m')" RESET="$(printf '\033[0m')"
}

say() { printf '%s\n' "$*"; }
ok() { printf '%s%s%s\n' "$GREEN" "$*" "$RESET"; }

fail() {
  printf '\n%sStopped:%s %s\n' "$RED" "$RESET" "$1" >&2
  [ -z "${2:-}" ] || printf '%sWhat to do:%s %s\n' "$BOLD" "$RESET" "$2" >&2
  exit 1
}

describe_run() {
  run_name=installer nothing_done="nothing was installed" page_script=install
  [ "$removing" -eq 1 ] || return 0
  run_name=uninstaller nothing_done="nothing was changed" page_script=uninstall
}

platform_asset() {
  os="$(uname -s)"
  arch="$(uname -m)"
  case "$os" in
    Darwin)
      os=macos
      [ "$(sysctl -n hw.optional.arm64 2>/dev/null || echo 0)" = 1 ] && arch=arm64 ;;
    Linux) os=linux ;;
    MINGW*|MSYS*|CYGWIN*)
      fail "This is the $run_name for Mac and Linux." \
        "On Windows, open PowerShell and run: irm $FREETVBOX_RELEASES/latest/download/$page_script.ps1 | iex" ;;
    *) fail "This computer ($os) is not supported." "Use a Mac, a Windows PC, or a Linux PC." ;;
  esac
  case "$arch" in
    x86_64|amd64) arch=x64 ;;
    arm64|aarch64) arch=arm64 ;;
    armv*) fail "This computer runs 32-bit Linux ($arch), and the $run_name needs 64-bit Linux." \
      "On a Raspberry Pi, use the 64-bit Raspberry Pi OS, or use another computer." ;;
    *) fail "This computer's processor ($arch) is not supported." \
      "Use a Mac, a Windows PC, or a 64-bit Linux PC." ;;
  esac
  case "$os" in
    macos) require_macos ;;
    linux) require_linux_libraries "$arch" ;;
  esac
  printf 'freetvbox-installer-%s-%s' "$os" "$arch"
}

require_macos() {
  macos_version="$(sw_vers -productVersion 2>/dev/null || true)"
  case "${macos_version%%.*}" in
    ''|*[!0-9]*) return 0 ;;
  esac
  [ "${macos_version%%.*}" -ge "$OLDEST_MACOS" ] ||
    fail "This Mac runs macOS $macos_version, and the $run_name needs macOS $OLDEST_MACOS or newer." \
      "Update macOS, or use another computer."
}

require_linux_libraries() {
  case "$1" in
    x64) loader=/lib64/ld-linux-x86-64.so.2 ;;
    *) loader=/lib/ld-linux-aarch64.so.1 ;;
  esac
  [ ! -e "$loader" ] || { require_glibc; return 0; }
  for musl_loader in /lib/ld-musl-*; do
    [ ! -e "$musl_loader" ] ||
      fail "This Linux system uses the musl C library (Alpine Linux does), and the $run_name needs glibc." \
        "Use a computer with Ubuntu, Debian, Fedora, Arch or Raspberry Pi OS, or a Mac or Windows PC."
  done
  fail "This Linux system has no 64-bit system libraries ($loader), so the $run_name cannot run." \
    "Use 64-bit Linux. On a Raspberry Pi, use the 64-bit Raspberry Pi OS."
}

require_glibc() {
  glibc_version="$(getconf GNU_LIBC_VERSION 2>/dev/null || true)"
  glibc_minor="${glibc_version#glibc 2.}"
  glibc_minor="${glibc_minor%%.*}"
  case "$glibc_minor" in
    ''|*[!0-9]*) return 0 ;;
  esac
  [ "$glibc_minor" -ge "$OLDEST_GLIBC_MINOR" ] ||
    fail "This Linux system is too old: it has $glibc_version, and the $run_name needs glibc 2.$OLDEST_GLIBC_MINOR or newer." \
      "Update Linux, or use another computer."
}

release_url() {
  if [ -n "${release_version:-}" ] && [ "$release_version" != unknown ]; then
    printf '%s/download/v%s/%s' "$FREETVBOX_RELEASES" "$release_version" "$1"
  else
    printf '%s/latest/download/%s' "$FREETVBOX_RELEASES" "$1"
  fi
}

download() {
  if command -v curl >/dev/null 2>&1; then
    if [ "${2##*/}" = "${asset:-}" ] && [ -t 2 ]; then
      curl -fL --proto '=https,file' --progress-bar "$1" -o "$2"
    else
      curl -fsSL --proto '=https,file' "$1" -o "$2"
    fi
  elif command -v wget >/dev/null 2>&1; then
    wget -q "$1" -O "$2"
  else
    fail "This computer has neither curl nor wget, so the $run_name cannot download." \
      "Install curl, then run this command again."
  fi
}

fetch_asset() {
  url="$(release_url "$1")"
  code=0
  command -v curl >/dev/null 2>&1 && downloader=curl || downloader=wget
  download "$url" "$2/$1" || code=$?
  [ "$code" -eq 0 ] && return 0
  if [ "$code" -eq 22 ] || [ "$code" -eq 8 ]; then
    fail "The $run_name file was not found at $url" \
      "Check the version number, or ask the person who sent you this command."
  fi
  case "$downloader-$code" in
    curl-60|curl-77|wget-5)
      fail "This computer could not check the security certificate of the download server." \
        "Check that the clock is right and that the ca-certificates package is installed, then run the command again." ;;
    curl-23|wget-3)
      fail "The download could not be saved." "Free some disk space, then run the command again." ;;
    curl-5)
      fail "The proxy server in this computer's settings was not found." \
        "Correct or remove the https_proxy setting, then run the command again." ;;
  esac
  fail "The download did not work." \
    "Check that this computer is online${https_proxy:+ and that the proxy $https_proxy works}, then run the command again."
}

sha256_of() {
  if command -v sha256sum >/dev/null 2>&1; then
    sha256sum "$1" | awk '{print $1}'
  elif command -v shasum >/dev/null 2>&1; then
    shasum -a 256 "$1" | awk '{print $1}'
  else
    fail "This computer cannot check the download (no sha256sum or shasum)." \
      "Install the coreutils package, then run this command again."
  fi
}

expected_sha256() {
  awk -v name="$1" '$2 == name || $2 == "*" name {print $1}' "$2"
}

check_download() {
  expected="$(expected_sha256 "$1" "$work/$SUMS_ASSET")"
  [ -n "$expected" ] || fail "The release does not list a checksum for $1." \
    "Try again later, or ask the person who sent you this command."
  [ "$(sha256_of "$work/$1")" = "$expected" ] || fail "The download is damaged (checksum mismatch)." \
    "Run the command again. If it happens again, ask the person who sent you this command."
}

require_signature_tools() {
  [ -n "$INSTALLER_KEY" ] || fail "This copy of the $run_name has no signing key, so it cannot check downloads." \
    "Use the $page_script command from the Freetvbox page on GitHub."
  command -v openssl >/dev/null 2>&1 && return 0
  command -v awk >/dev/null 2>&1 && command -v od >/dev/null 2>&1 ||
    fail "This computer cannot check the download signature (no openssl, awk or od)." \
      "Install the openssl package, then run this command again."
}

write_public_key() {
  printf '%s\n' '-----BEGIN PUBLIC KEY-----'
  printf '%s\n' "$INSTALLER_KEY" | fold -w 64
  printf '%s\n' '-----END PUBLIC KEY-----'
}

signature_matches() {
  if command -v openssl >/dev/null 2>&1; then
    write_public_key > "$work/installer-key.pem"
    openssl dgst -sha256 -verify "$work/installer-key.pem" -signature "$1" "$2" >/dev/null 2>&1
  else
    signature_matches_awk "$1" "$2"
  fi
}

signature_matches_awk() {
  {
    printf 'key %s\n' "$INSTALLER_KEY"
    printf 'digest %s\n' "$(sha256_of "$2")"
    od -An -v -tu1 "$1"
  } | awk '
    function bytes_of_base64(text, bytes,   i, value, bits, held, count) {
      for (i = 1; i <= length(text); i++) {
        value = index(BASE64, substr(text, i, 1)) - 1
        if (value < 0) break
        held = held * 64 + value
        bits += 6
        if (bits >= 8) {
          bits -= 8
          bytes[++count] = int(held / 2 ^ bits)
          held %= 2 ^ bits
        }
      }
      return count
    }
    function limbs_of_bytes(bytes, first, limbs,   i, at) {
      for (i = 0; i < LIMBS; i++) {
        at = first + 3 * (LIMBS - 1 - i)
        limbs[i] = bytes[at] * 65536 + bytes[at + 1] * 256 + bytes[at + 2]
      }
    }
    function reaches_modulus(limbs, extra,   i) {
      if (extra) return 1
      for (i = LIMBS - 1; i >= 0; i--) if (limbs[i] != modulus[i]) return limbs[i] > modulus[i]
      return 1
    }
    function reduce(limbs, extra,   i, value, borrow) {
      if (!reaches_modulus(limbs, extra)) return
      for (i = 0; i < LIMBS; i++) {
        value = limbs[i] - modulus[i] - borrow
        borrow = value < 0
        limbs[i] = value + borrow * BASE
      }
    }
    function double(limbs,   i, value, carry) {
      for (i = 0; i < LIMBS; i++) {
        value = limbs[i] * 2 + carry
        carry = value >= BASE
        limbs[i] = value - carry * BASE
      }
      reduce(limbs, carry)
    }
    function negative_inverse(odd,   i, inverse) {
      inverse = 1
      for (i = 0; i < 5; i++) inverse = (inverse * ((BASE + 2 - (odd * inverse) % BASE) % BASE)) % BASE
      return BASE - inverse
    }
    function montgomery_multiply(left, right, result,   i, j, factor, value, carry, total) {
      for (i = 0; i <= LIMBS; i++) total[i] = 0
      for (i = 0; i < LIMBS; i++) {
        value = total[0] + left[i] * right[0]
        factor = ((value % BASE) * inverse_factor) % BASE
        carry = int((value + factor * modulus[0]) / BASE)
        for (j = 1; j < LIMBS; j++) {
          value = total[j] + left[i] * right[j] + factor * modulus[j] + carry
          carry = int(value / BASE)
          total[j - 1] = value - carry * BASE
        }
        value = total[LIMBS] + carry
        total[LIMBS] = int(value / BASE)
        total[LIMBS - 1] = value - total[LIMBS] * BASE
      }
      reduce(total, total[LIMBS])
      for (i = 0; i < LIMBS; i++) result[i] = total[i]
    }
    function padded_digest(text, bytes,   i, count, parts) {
      bytes[1] = 0
      bytes[2] = 1
      for (i = 3; i <= SIZE - 52; i++) bytes[i] = 255
      bytes[SIZE - 51] = 0
      count = split(SHA256_PREFIX, parts, " ")
      for (i = 1; i <= count; i++) bytes[SIZE - 51 + i] = parts[i]
      for (i = 0; i < 32; i++) {
        bytes[SIZE - 31 + i] = (index(HEX, substr(text, 2 * i + 1, 1)) - 1) * 16 + \
          index(HEX, substr(text, 2 * i + 2, 1)) - 1
      }
    }
    BEGIN {
      SIZE = 384
      LIMBS = 128
      BASE = 16777216
      KEY_SIZE = 422
      HEX = "0123456789abcdef"
      BASE64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/"
      SHA256_PREFIX = "48 49 48 13 6 9 96 134 72 1 101 3 4 2 1 5 0 4 32"
    }
    $1 == "key" { key_size = bytes_of_base64($2, key); next }
    $1 == "digest" { digest = $2; next }
    { for (i = 1; i <= NF; i++) signature[++signature_size] = $i }
    END {
      exponent = key[418] " " key[419] " " key[420] " " key[421] " " key[422]
      if (key_size != KEY_SIZE || exponent != "2 3 1 0 1") exit 1
      if (signature_size != SIZE || length(digest) != 64) exit 1
      limbs_of_bytes(key, KEY_SIZE - 5 - SIZE + 1, modulus)
      limbs_of_bytes(signature, 1, signed)
      if (reaches_modulus(signed, 0)) exit 1
      inverse_factor = negative_inverse(modulus[0])
      for (i = 0; i < LIMBS; i++) power[i] = signed[i]
      for (i = 0; i < LIMBS * 24; i++) double(power)
      for (i = 0; i < 16; i++) montgomery_multiply(power, power, power)
      montgomery_multiply(power, signed, power)
      padded_digest(digest, padded)
      limbs_of_bytes(padded, 1, expected)
      for (i = 0; i < LIMBS; i++) if (power[i] != expected[i]) exit 1
      print "verified"
    }' | grep -qx verified
}

check_signature() {
  signature_matches "$work/$SIGNATURE_ASSET" "$work/$SUMS_ASSET" ||
    fail "The release signature does not match, so $nothing_done." \
      "Do not use this download. Ask the person who sent you this command."
}

signed_version() {
  sed -n 's/^# Freetvbox \([0-9][0-9.]*\)$/\1/p' "$1" | head -n 1
}

version_older() {
  [ "$1" != "$2" ] || return 1
  [ "$(printf '%s\n%s\n' "$1" "$2" | sort -t. -k1,1n -k2,2n -k3,3n | head -n 1)" = "$1" ]
}

check_release_version() {
  signed="$(signed_version "$work/$SUMS_ASSET")"
  [ -n "$signed" ] || fail "The release does not name its version." \
    "Try again later, or ask the person who sent you this command."
  [ "$release_version" = unknown ] && release_version="$signed"
  [ "$signed" = "$release_version" ] || fail "The release files are for version $signed, not $release_version." \
    "Run the command again. If it happens again, ask the person who sent you this command."
  [ "$updating" -eq 1 ] && [ -z "$FREETVBOX_VERSION" ] || return 0
  installed="$(cat "$HOME/.local/share/freetvbox/version" 2>/dev/null || true)"
  case "$installed" in [0-9]*) ;; *) return 0 ;; esac
  version_older "$signed" "$installed" || return 0
  fail "The release ($signed) is older than the installed version ($installed), so nothing was installed." \
    "Run the command again later, or ask the person who sent you this command."
}

resolve_version() {
  pinned="${FREETVBOX_VERSION#v}"
  if [ -n "$pinned" ]; then printf '%s' "$pinned"; return 0; fi
  command -v curl >/dev/null 2>&1 || { printf unknown; return 0; }
  final="$(curl -fsSIL --proto '=https,file' -o /dev/null -w '%{url_effective}' \
    "$FREETVBOX_RELEASES/latest" 2>/dev/null)" || final=""
  tag="${final##*/}"
  case "$tag" in
    v[0-9]*) printf '%s' "${tag#v}" ;;
    *) printf unknown ;;
  esac
}

save_release_source() {
  if [ -n "${FREETVBOX_RELEASES_OVERRIDE:-}" ]; then
    printf '%s\n' "$FREETVBOX_RELEASES" > "$1/releases"
  else
    rm -f "$1/releases"
  fi
}

quoted() {
  printf "'%s'" "$(printf '%s' "$1" | sed "s/'/'\\\\''/g")"
}

write_launcher() {
  cat > "$1" <<LAUNCHER
#!/bin/sh
program_dir=$(quoted "$2")
if [ -z "\${FREETVBOX_RELEASES:-}" ] && [ -f "\$program_dir/releases" ]; then
  FREETVBOX_RELEASES="\$(cat "\$program_dir/releases")"
  export FREETVBOX_RELEASES
fi
case "\${1:-}" in
  --version|-v)
    cat "\$program_dir/version"
    exit 0 ;;
  update)
    exec sh "\$program_dir/$SCRIPT_ASSET" update ;;
esac
unset http_proxy HTTP_PROXY
exec "\$program_dir/$PROGRAM_NAME" "\$@"
LAUNCHER
  chmod +x "$1"
}

install_command() {
  program_dir="$HOME/.local/share/freetvbox"
  bin_dir="$HOME/.local/bin"
  launcher="$bin_dir/freetvbox"
  [ -e "$launcher" ] && launcher_existed=1 || launcher_existed=0
  save_command "$1" "$2" && return 0
  rm -f "$program_dir/$PROGRAM_NAME.new" "$program_dir/$SCRIPT_ASSET.new" "$launcher.new"
  fail "The freetvbox command could not be saved in $program_dir." \
    "Check that you can write to that folder and that the disk is not full, then run the command again."
}

save_command() {
  mkdir -p "$program_dir" "$bin_dir" &&
    cp "$1" "$program_dir/$PROGRAM_NAME.new" &&
    chmod +x "$program_dir/$PROGRAM_NAME.new" &&
    mv -f "$program_dir/$PROGRAM_NAME.new" "$program_dir/$PROGRAM_NAME" &&
    cp "$2" "$program_dir/$SCRIPT_ASSET.new" &&
    mv -f "$program_dir/$SCRIPT_ASSET.new" "$program_dir/$SCRIPT_ASSET" &&
    printf '%s\n' "$release_version" > "$program_dir/version" &&
    save_release_source "$program_dir" &&
    write_launcher "$launcher.new" "$program_dir" &&
    mv -f "$launcher.new" "$launcher"
}

profile_for_shell() {
  case "$(basename "${SHELL:-sh}")" in
    zsh) printf '~/.zprofile' ;;
    bash) [ "$(uname -s)" = Darwin ] && printf '~/.bash_profile' || printf '~/.bashrc' ;;
    fish) printf '~/.config/fish/config.fish' ;;
    *) printf '~/.profile' ;;
  esac
}

path_line_for_shell() {
  case "$(basename "${SHELL:-sh}")" in
    fish) printf 'fish_add_path $HOME/.local/bin' ;;
    *) printf 'export PATH="$HOME/.local/bin:$PATH"' ;;
  esac
}

warn_other_command() {
  found="$(command -v freetvbox 2>/dev/null || true)"
  case "$found" in ''|"$launcher") return 0 ;; esac
  say ""
  say "Another freetvbox command is first on your PATH: $found"
  say "Delete it, or run this one by its full name: $launcher"
}

terminal_device() {
  terminal=""
  [ "$(uname -s)" != Darwin ] || terminal="/dev/$(ps -o tty= -p $$ 2>/dev/null | tr -d ' ')"
  [ -c "$terminal" ] && printf '%s' "$terminal" || printf /dev/tty
}

announce_command() {
  warn_other_command
  [ "$launcher_existed" -eq 0 ] || return 0
  say ""
  ok "The freetvbox command is now on this computer. Run it later with: freetvbox check <box-address>"
  case ":$PATH:" in *":$bin_dir:"*) return 0 ;; esac
  say "~/.local/bin is not on your PATH yet. Add this line to $(profile_for_shell):"
  say "  $(path_line_for_shell)"
  say "Then open a new Terminal window."
}

has_terminal() { (exec < /dev/tty) 2>/dev/null; }

asks_nothing() {
  for argument in "$@"; do
    case "$argument" in --yes|--dry-run|--cancel|--finish|--help|-h) return 0 ;; esac
  done
  return 1
}

require_terminal_to_uninstall() {
  has_terminal || asks_nothing "$@" ||
    fail "The uninstall needs an answer, and there is no terminal window to ask in. Nothing was changed." \
      "Open Terminal and paste the uninstall command there, or add the box address, --yes and either --keep-recordings or --delete-recordings."
}

starts_here() {
  chmod +x "$1" 2>/dev/null && "$1" --help >/dev/null 2>&1 < /dev/null
}

find_program_that_starts() {
  program="$work/$asset"
  starts_here "$program" && return 0
  home_work="$(mktemp -d "$HOME/.freetvbox-uninstall-XXXXXX" 2>/dev/null)" || home_work=""
  if [ -n "$home_work" ] && cp "$program" "$home_work/$PROGRAM_NAME" 2>/dev/null; then
    program="$home_work/$PROGRAM_NAME"
    starts_here "$program" && return 0
  fi
  fail "This computer did not start the uninstaller. Nothing was changed." \
    "Check that the disk is not full and that security software did not block it, or use another computer."
}

run_uninstall() {
  find_program_that_starts
  terminal=/dev/null
  if has_terminal; then terminal="$(terminal_device)"; fi
  unset http_proxy HTTP_PROXY
  exit_code=0
  FREETVBOX_RUN_ONCE=1 "$program" "$@" < "$terminal" || exit_code=$?
  exit "$exit_code"
}

delete_work() {
  rm -rf "$work"
  [ -z "$home_work" ] || rm -rf "$home_work"
}

main() {
  if [ -z "$INSTALLER_KEY" ]; then
    echo "This MightyBox source preview has no signing key. No signed installer is available." >&2
    exit 1
  fi
  setup_colour
  if [ "$DEFAULT_COMMAND" = uninstall ] && [ "${1:-}" != uninstall ]; then
    set -- uninstall "$@"
  fi
  updating=0 removing=0
  case "${1:-}" in
    update) updating=1 ;;
    uninstall) removing=1 ;;
  esac
  describe_run
  say ""
  say "${BOLD}Freetvbox $run_name${RESET}"
  if [ "$removing" -eq 1 ]; then
    say "${DIM}Removes Freetvbox from the box and starts the Fetch software again.${RESET}"
  else
    say "${DIM}Turns a Fetch Mighty box into a Freetvbox.${RESET}"
  fi
  say ""

  if [ "$removing" -eq 1 ]; then
    require_terminal_to_uninstall "$@"
  elif [ "$updating" -eq 0 ]; then
    has_terminal || fail "The installer needs a terminal window to ask questions." \
      "Open Terminal and paste the install command there."
  fi

  asset="$(platform_asset)"
  require_signature_tools
  work="$(mktemp -d 2>/dev/null || mktemp -d -t freetvbox 2>/dev/null)" ||
    fail "This computer could not make a temporary folder." \
      "Free some disk space, then run the command again."
  home_work=""
  trap delete_work EXIT
  trap 'delete_work; exit 130' INT TERM HUP

  release_version="$(resolve_version)"
  say "Downloading the $run_name${FREETVBOX_VERSION:+ (version ${FREETVBOX_VERSION#v})}"
  fetch_asset "$SUMS_ASSET" "$work"
  fetch_asset "$SIGNATURE_ASSET" "$work"
  check_signature
  check_release_version
  fetch_asset "$asset" "$work"
  if [ "$removing" -eq 1 ]; then
    check_download "$asset"
    ok "Download checked"
    run_uninstall "$@"
  fi
  fetch_asset "$SCRIPT_ASSET" "$work"
  check_download "$asset"
  check_download "$SCRIPT_ASSET"
  ok "Download checked"

  install_command "$work/$asset" "$work/$SCRIPT_ASSET"

  if [ "$updating" -eq 1 ]; then
    ok "Freetvbox $(cat "$program_dir/version") is installed."
    announce_command
    exit 0
  fi

  if [ "$#" -eq 0 ]; then set -- install; fi
  exit_code=0
  "$launcher" "$@" < "$(terminal_device)" || exit_code=$?
  announce_command
  exit "$exit_code"
}

main "$@"
