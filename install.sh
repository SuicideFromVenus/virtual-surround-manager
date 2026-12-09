#!/usr/bin/env bash
# ╔══════════════════════════════════════════════════════════════════════╗
# ║  Virtual Surround Manager: build-from-source installer               ║
# ║  Supports: Arch · Debian/Ubuntu · Fedora (and their derivatives)     ║
# ╚══════════════════════════════════════════════════════════════════════╝
set -Eeuo pipefail

APP_NAME="Virtual Surround Manager"
APP_BIN="virtual-surround-manager"
APP_ID="de.berny23.virtual_surround_manager"
REPO_URL="https://github.com/Berny23/virtual-surround-manager.git"
ADDONS_URL="https://invent.kde.org/libraries/kirigami-addons.git"
MIN_CMAKE="3.28"

# ─── defaults ───────────────────────────────────────────────────────────
PREFIX="/usr/local"
BUILD_TYPE="Release"
JOBS="$(nproc 2>/dev/null || echo 2)"
ASSUME_YES=0
SKIP_DEPS=0
KEEP_BUILD=0
DO_UNINSTALL=0
SRC_DIR=""
BRANCH=""
LOG_FILE="$(mktemp -t vsm-install.XXXXXX.log)"
WORK_DIR=""
SUDO=""
SPIN_PID=""

# ─── colours / glyphs ───────────────────────────────────────────────────
if [[ -t 1 ]] && [[ "${NO_COLOR:-}" == "" ]]; then
  R=$'\e[0m'; B=$'\e[1m'; D=$'\e[2m'
  C1=$'\e[36m'; C2=$'\e[36m'; C3=$'\e[1;36m'
  C4=$'\e[36m'; C5=$'\e[36m'; C6=$'\e[36m'
  OK=$'\e[32m'; WARN=$'\e[33m'; ERR=$'\e[31m'
  TTY=1
else
  R=""; B=""; D=""; C1=""; C2=""; C3=""; C4=""; C5=""; C6=""; OK=""; WARN=""; ERR=""; TTY=0
fi

banner() {
  echo
  echo "  ${B}${APP_NAME}${R} ${D}- source installer${R}"
  echo "  ${D}Qt6 / Kirigami / PipeWire${R}"
  echo
}

step()  { echo; echo "${B}${C3}◆ $*${R}"; }
info()  { echo "  ${C2}›${R} $*"; }
ok()    { echo "  ${OK}✔${R} $*"; }
warn()  { echo "  ${WARN}⚠${R} $*"; }
die()   { stop_spin; echo; echo "  ${ERR}✘ $*${R}" >&2; echo "  ${D}Full log: ${LOG_FILE}${R}" >&2; exit 1; }

# ─── spinner ────────────────────────────────────────────────────────────
start_spin() {
  [[ $TTY -eq 1 ]] || { echo "  … $1"; return; }
  local msg="$1"
  (
    local f=(⠋ ⠙ ⠹ ⠸ ⠼ ⠴ ⠦ ⠧ ⠇ ⠏) i=0
    tput civis 2>/dev/null || true
    while :; do
      printf "\r  %s%s%s %s" "$C2" "${f[i++ % 10]}" "$R" "$msg"
      sleep 0.08
    done
  ) &
  SPIN_PID=$!
}
stop_spin() {
  if [[ -n "$SPIN_PID" ]]; then
    kill "$SPIN_PID" 2>/dev/null || true
    wait "$SPIN_PID" 2>/dev/null || true
    SPIN_PID=""
    printf "\r\e[K"
    tput cnorm 2>/dev/null || true
  fi
}

# run <label> <cmd...> : spinner + log, dies on failure
run() {
  local label="$1"; shift
  echo "### $label :: $*" >>"$LOG_FILE"
  start_spin "$label"
  if "$@" >>"$LOG_FILE" 2>&1; then
    stop_spin; ok "$label"
  else
    stop_spin
    echo "  ${ERR}✘ ${label}${R}" >&2
    echo "${D}── last log lines ──${R}" >&2
    tail -n 25 "$LOG_FILE" >&2
    die "Step failed: $label"
  fi
}
# try <label> <cmd...> : like run, but returns 1 instead of dying
try() {
  local label="$1"; shift
  echo "### $label :: $*" >>"$LOG_FILE"
  start_spin "$label"
  if "$@" >>"$LOG_FILE" 2>&1; then stop_spin; ok "$label"; return 0
  else stop_spin; warn "$label ${D}(skipped)${R}"; return 1; fi
}

cleanup() {
  stop_spin
  tput cnorm 2>/dev/null || true
  if [[ -n "$WORK_DIR" && -d "$WORK_DIR" && $KEEP_BUILD -eq 0 ]]; then rm -rf "$WORK_DIR"; fi
}
trap cleanup EXIT
trap 'die "Unexpected error on line $LINENO"' ERR
trap 'echo; warn "Interrupted."; exit 130' INT

# ─── usage ──────────────────────────────────────────────────────────────
usage() {
cat <<USAGE
${B}Usage:${R} ./install.sh [options]

  --user               Install to ~/.local (no root needed for the install step)
  --prefix <dir>       Install prefix (default: /usr/local)
  --debug              Build with debug symbols instead of Release
  --jobs <n>           Parallel build jobs (default: $JOBS)
  --src <dir>          Use this source tree (default: script directory, else git clone)
  --branch <name>      Branch/tag to clone if no source tree is found
  --no-deps            Don't install system packages
  --keep-build         Keep the build directory afterwards
  -y, --yes            Non-interactive (assume yes)
  --uninstall          Remove a previous install (uses the saved manifest)
  -h, --help           Show this help
USAGE
}

while [[ $# -gt 0 ]]; do
  case "$1" in
    --user)       PREFIX="$HOME/.local" ;;
    --prefix)     PREFIX="${2:?--prefix needs a value}"; shift ;;
    --debug)      BUILD_TYPE="Debug" ;;
    --jobs|-j)    JOBS="${2:?--jobs needs a value}"; shift ;;
    --src)        SRC_DIR="${2:?--src needs a value}"; shift ;;
    --branch)     BRANCH="${2:?--branch needs a value}"; shift ;;
    --no-deps)    SKIP_DEPS=1 ;;
    --keep-build) KEEP_BUILD=1 ;;
    -y|--yes)     ASSUME_YES=1 ;;
    --uninstall)  DO_UNINSTALL=1 ;;
    -h|--help)    usage; exit 0 ;;
    *) echo "Unknown option: $1"; usage; exit 1 ;;
  esac
  shift
done

confirm() {
  [[ $ASSUME_YES -eq 1 ]] && return 0
  local ans; read -r -p "  ${C2}?${R} $1 [Y/n] " ans </dev/tty || return 0
  [[ -z "$ans" || "$ans" =~ ^[Yy] ]]
}

# ─── environment detection ──────────────────────────────────────────────
FAMILY=""; DISTRO_NAME="Unknown"
detect_distro() {
  [[ -r /etc/os-release ]] || die "Cannot read /etc/os-release — unsupported system."
  # shellcheck disable=SC1091
  . /etc/os-release
  DISTRO_NAME="${PRETTY_NAME:-$ID}"
  local ids=" ${ID:-} ${ID_LIKE:-} "
  if   [[ $ids == *" arch "* ]];   then FAMILY="arch"
  elif [[ $ids == *" debian "* || $ids == *" ubuntu "* ]]; then FAMILY="debian"
  elif [[ $ids == *" fedora "* || $ids == *" rhel "* ]];   then FAMILY="fedora"
  else die "Unsupported distro '${DISTRO_NAME}'. Supported: Arch, Debian/Ubuntu, Fedora families."; fi
}

setup_sudo() {
  if [[ $EUID -eq 0 ]]; then SUDO=""; return; fi
  command -v sudo >/dev/null 2>&1 || die "sudo not found. Re-run as root, or install sudo."
  SUDO="sudo"
  info "Requesting sudo (needed for packages${PREFIX:+ / installing to $PREFIX})"
  sudo -v || die "sudo authentication failed."
  # keep the ticket alive while we work
  ( while kill -0 "$$" 2>/dev/null; do sudo -n true 2>/dev/null; sleep 50; done ) &
}

need_root_for_prefix() {
  mkdir -p "$PREFIX" 2>/dev/null || true
  [[ -w "$PREFIX" ]] && return 1 || return 0
}

# ─── package management ─────────────────────────────────────────────────
APT_UPDATED=0
pm_install() {   # pm_install <pkgs...>  (all-or-nothing)
  case "$FAMILY" in
    arch)   $SUDO pacman -S --needed --noconfirm "$@" ;;
    debian) $SUDO env DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends "$@" ;;
    fedora) $SUDO dnf install -y --setopt=install_weak_deps=False "$@" ;;
  esac
}
pm_exists() {    # does this package name exist in the repos?
  case "$FAMILY" in
    arch)   pacman -Si "$1" >/dev/null 2>&1 ;;
    debian) apt-cache show "$1" >/dev/null 2>&1 ;;
    fedora) dnf -q list --available "$1" >/dev/null 2>&1 || rpm -q "$1" >/dev/null 2>&1 ;;
  esac
}
# first_of a b c  -> prints first package name that exists
first_of() { local p; for p in "$@"; do if pm_exists "$p"; then echo "$p"; return 0; fi; done; return 1; }

pm_refresh() {
  case "$FAMILY" in
    arch)   run "Syncing package databases" $SUDO pacman -Sy ;;
    debian) run "Updating apt index" $SUDO apt-get update ;;
    fedora) run "Refreshing dnf metadata" $SUDO dnf makecache ;;
  esac
}

install_deps() {
  step "Installing dependencies  ${D}(${DISTRO_NAME})${R}"
  pm_refresh

  local required=() optional=()
  case "$FAMILY" in
    arch)
      required=(base-devel git cmake ninja extra-cmake-modules gettext pkgconf
                qt6-base qt6-declarative qt6-svg
                kirigami kirigami-addons ki18n kcoreaddons kiconthemes kconfig qqc2-desktop-style
                libpipewire pipewire pipewire-audio)
      optional=(breeze)
      ;;
    debian)
      required=(build-essential git cmake ninja-build pkg-config extra-cmake-modules gettext
                qt6-base-dev qt6-declarative-dev qt6-svg-dev libgl1-mesa-dev
                libkf6i18n-dev libkf6coreaddons-dev libkf6iconthemes-dev libkf6config-dev
                libpipewire-0.3-dev pipewire libpipewire-0.3-modules)
      ;;
    fedora)
      required=(gcc-c++ git cmake ninja-build extra-cmake-modules gettext pkgconf-pkg-config
                qt6-qtbase-devel qt6-qtdeclarative-devel qt6-qtsvg-devel
                kf6-ki18n-devel kf6-kcoreaddons-devel kf6-kiconthemes-devel kf6-kconfig-devel
                kf6-kirigami-devel kf6-kirigami-addons kf6-qqc2-desktop-style
                pipewire-devel pipewire)
      optional=(kf6-kirigami-addons-devel kf6-qqc2-desktop-style-devel kf6-breeze-icons)
      ;;
  esac

  # Debian names vary between releases — resolve the alternates dynamically.
  if [[ $FAMILY == debian ]]; then
    local resolved
    local -a groups=(
      "libkf6kirigami-dev kirigami-dev libkirigami-dev"
      "qml6-module-org-kde-kirigami"
      "qml6-module-org-kde-kirigamiaddons-formcard qml6-module-org-kde-kirigamiaddons-components"
      "libkf6qqc2desktopstyle-dev qqc2-desktop-style-dev"
      "qml6-module-org-kde-qqc2desktopstyle qml6-module-org-kde-desktop"
      "qml6-module-qtquick qml6-module-qtquick-controls"
      "qml6-module-qtquick-layouts"
      "qml6-module-qtquick-templates"
      "qml6-module-qtquick-window"
      "kirigami-addons-dev libkirigami-addons-dev"
      "breeze-icon-theme"
    )
    local g
    for g in "${groups[@]}"; do
      # shellcheck disable=SC2086
      if resolved="$(first_of $g)"; then
        required+=("$resolved")
      else
        # kirigami-addons-dev & breeze are nice-to-have; others get fallback handling later
        warn "No package found for: ${D}${g}${R}"
      fi
    done
  fi

  info "Installing $(( ${#required[@]} )) required packages"
  if [[ $FAMILY == debian || $FAMILY == arch || $FAMILY == fedora ]]; then
    start_spin "Installing build & runtime dependencies (this can take a minute)"
    echo "### install required :: ${required[*]}" >>"$LOG_FILE"
    if pm_install "${required[@]}" >>"$LOG_FILE" 2>&1; then
      stop_spin; ok "Core dependencies installed"
    else
      stop_spin
      echo "${D}── last log lines ──${R}" >&2; tail -n 20 "$LOG_FILE" >&2
      die "Dependency installation failed. Your distro release may be too old for KDE Frameworks 6 (need Debian 13 / Ubuntu 24.04+ / Fedora 40+ / Arch)."
    fi
  fi

  local p
  for p in "${optional[@]}"; do
    pm_exists "$p" && try "Optional: $p" pm_install "$p" || true
  done
}

# ─── toolchain sanity checks ────────────────────────────────────────────
ver_ge() { [[ "$(printf '%s\n%s\n' "$2" "$1" | sort -V | head -n1)" == "$2" ]]; }

check_toolchain() {
  step "Checking toolchain"
  local c
  for c in cmake ninja git g++ pkg-config msgfmt; do
    command -v "$c" >/dev/null 2>&1 || die "Missing tool: $c"
  done
  local cv; cv="$(cmake --version | awk 'NR==1{print $3}')"
  if ! ver_ge "$cv" "$MIN_CMAKE"; then
    warn "CMake $cv is older than required $MIN_CMAKE"
    if command -v pipx >/dev/null 2>&1 || command -v pip3 >/dev/null 2>&1; then
      if try "Fetching newer CMake from PyPI" bash -c \
        'python3 -m pip install --user --upgrade --break-system-packages cmake || python3 -m pip install --user --upgrade cmake'; then
        export PATH="$HOME/.local/bin:$PATH"; hash -r
        cv="$(cmake --version | awk 'NR==1{print $3}')"
      fi
    fi
    ver_ge "$cv" "$MIN_CMAKE" || die "CMake >= $MIN_CMAKE required (found $cv). Try a newer distro release or the Flatpak."
  fi
  ok "CMake $cv"
  pkg-config --exists libpipewire-0.3 || die "libpipewire-0.3 development files not found."
  ok "PipeWire $(pkg-config --modversion libpipewire-0.3)"
  ok "Qt6 $(pkg-config --modversion Qt6Core 2>/dev/null || echo detected)"
}

# Kirigami Addons (FormCard) is imported by the QML — build it if the distro lacks it.
have_formcard() {
  local d
  for d in /usr/lib/qt6/qml /usr/lib64/qt6/qml /usr/lib/*/qt6/qml /usr/local/lib/qt6/qml \
           /usr/local/lib64/qt6/qml "$PREFIX"/lib/qt6/qml "$PREFIX"/lib64/qt6/qml "$PREFIX"/lib/*/qt6/qml; do
    [[ -d "$d/org/kde/kirigamiaddons/formcard" ]] && return 0
  done
  return 1
}

ADDONS_PREFIX=""
ensure_kirigami_addons() {
  have_formcard && { ok "Kirigami Addons (FormCard) present"; return; }
  step "Kirigami Addons not packaged — building it from source"
  local d="$WORK_DIR/kirigami-addons"
  run "Cloning kirigami-addons" git clone --depth 1 "$ADDONS_URL" "$d"
  ADDONS_PREFIX="$PREFIX"
  run "Configuring kirigami-addons" cmake -S "$d" -B "$d/build" -G Ninja \
      -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$PREFIX" -DBUILD_TESTING=OFF
  run "Building kirigami-addons" cmake --build "$d/build" -j "$JOBS"
  if need_root_for_prefix; then
    run "Installing kirigami-addons" $SUDO cmake --install "$d/build"
  else
    run "Installing kirigami-addons" cmake --install "$d/build"
  fi
}

# ─── source acquisition ─────────────────────────────────────────────────
resolve_source() {
  step "Locating source"
  if [[ -z "$SRC_DIR" ]]; then
    local here; here="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
    if [[ -f "$here/CMakeLists.txt" && -d "$here/src" ]]; then SRC_DIR="$here"; fi
  fi
  if [[ -z "$SRC_DIR" || ! -f "$SRC_DIR/CMakeLists.txt" ]]; then
    SRC_DIR="$WORK_DIR/src"
    local args=(--depth 1); [[ -n "$BRANCH" ]] && args+=(--branch "$BRANCH")
    run "Cloning ${APP_NAME}" git clone "${args[@]}" "$REPO_URL" "$SRC_DIR"
  else
    ok "Using source tree: ${D}${SRC_DIR}${R}"
  fi
  local ver; ver="$(grep -oP 'VERSION \K[0-9.]+' "$SRC_DIR/CMakeLists.txt" | head -n1 || true)"
  [[ -n "$ver" ]] && info "Version ${B}${ver}${R}"
}

# ─── build & install ────────────────────────────────────────────────────
build_and_install() {
  step "Building ${APP_NAME}  ${D}(${BUILD_TYPE}, ${JOBS} jobs)${R}"
  local bdir="$WORK_DIR/build"
  local extra=()
  [[ -n "$ADDONS_PREFIX" ]] && extra+=(-DCMAKE_PREFIX_PATH="$ADDONS_PREFIX")
  run "Configuring (CMake + ECM)" cmake -S "$SRC_DIR" -B "$bdir" -G Ninja \
      -DCMAKE_BUILD_TYPE="$BUILD_TYPE" -DCMAKE_INSTALL_PREFIX="$PREFIX" "${extra[@]}"
  run "Compiling C++20 & QML" cmake --build "$bdir" -j "$JOBS"

  step "Installing to ${B}${PREFIX}${R}"
  local runner=()
  if need_root_for_prefix; then runner=($SUDO); fi
  run "Installing files" "${runner[@]}" cmake --install "$bdir"

  # Save manifest for --uninstall
  local mdir="$PREFIX/share/$APP_BIN"
  if [[ -f "$bdir/install_manifest.txt" ]]; then
    "${runner[@]}" mkdir -p "$mdir" 2>>"$LOG_FILE" || true
    "${runner[@]}" cp "$bdir/install_manifest.txt" "$mdir/install_manifest.txt" 2>>"$LOG_FILE" || true
  fi

  refresh_caches "${runner[@]}"
}

refresh_caches() {
  local runner=("$@")
  command -v update-desktop-database >/dev/null 2>&1 && \
    try "Updating desktop database" "${runner[@]}" update-desktop-database "$PREFIX/share/applications" || true
  command -v gtk-update-icon-cache >/dev/null 2>&1 && \
    try "Refreshing icon cache" "${runner[@]}" gtk-update-icon-cache -qtf "$PREFIX/share/icons/hicolor" || true
  command -v kbuildsycoca6 >/dev/null 2>&1 && \
    try "Rebuilding KDE service cache" kbuildsycoca6 || true
}

# ─── uninstall ──────────────────────────────────────────────────────────
do_uninstall() {
  step "Uninstalling ${APP_NAME}"
  local manifest="$PREFIX/share/$APP_BIN/install_manifest.txt"
  [[ -f "$manifest" ]] || die "No manifest at $manifest — nothing to uninstall for prefix $PREFIX."
  local runner=(); need_root_for_prefix && { setup_sudo; runner=($SUDO); }
  local n=0 f
  while IFS= read -r f; do
    [[ -e "$f" || -L "$f" ]] && { "${runner[@]}" rm -f "$f" && n=$((n+1)); }
  done <"$manifest"
  "${runner[@]}" rm -f "$manifest"
  "${runner[@]}" rmdir "$PREFIX/share/$APP_BIN/hrir_wav" "$PREFIX/share/$APP_BIN" 2>/dev/null || true
  ok "Removed $n files"
  refresh_caches "${runner[@]}"
  echo; echo "  ${OK}${B}Uninstalled.${R} Your user settings in ~/.config were left untouched."
  exit 0
}

# ─── post-install ───────────────────────────────────────────────────────
finish() {
  echo
  echo "  ${OK}${B}Done.${R} ${APP_NAME} is installed."
  echo
  echo "  ${B}Launch:${R}     ${APP_BIN}   ${D}(or \"Virtual Surround\" in your app menu)${R}"
  echo "  ${B}Binary:${R}     ${PREFIX}/bin/${APP_BIN}"
  echo "  ${B}Uninstall:${R}  ./install.sh --uninstall$([[ "$PREFIX" != "/usr/local" ]] && echo " --prefix $PREFIX")"
  if [[ ":$PATH:" != *":$PREFIX/bin:"* ]]; then
    echo
    warn "${PREFIX}/bin is not in your PATH. Add to your shell profile:"
    echo "      ${D}export PATH=\"${PREFIX}/bin:\$PATH\"${R}"
  fi
  echo
  echo "  ${D}In games, pick real 7.1/5.1 output and turn off any in-game${R}"
  echo "  ${D}headphone virtualization. Log: ${LOG_FILE}${R}"
  echo
}

check_pipewire_runtime() {
  step "Checking audio stack"
  if command -v pw-cli >/dev/null 2>&1 && pw-cli info 0 >/dev/null 2>&1; then
    ok "PipeWire is running"
  else
    warn "PipeWire doesn't appear to be running right now (needed at runtime)."
    info "On most distros: ${D}systemctl --user enable --now pipewire pipewire-pulse wireplumber${R}"
  fi
}

# ─── main ───────────────────────────────────────────────────────────────
main() {
  banner
  [[ $EUID -eq 0 && "$PREFIX" == "$HOME/.local" ]] && warn "Running as root with --user installs into root's home."

  if [[ $DO_UNINSTALL -eq 1 ]]; then do_uninstall; fi

  detect_distro
  info "Detected ${B}${DISTRO_NAME}${R} ${D}(${FAMILY} family, $(uname -m))${R}"
  if [[ -e /run/ostree-booted ]]; then
    warn "Immutable (ostree) system detected — system packages can't be installed normally."
    warn "Strongly consider the Flatpak or AppImage from the project's releases instead."
    confirm "Continue anyway?" || exit 1
  fi
  info "Prefix: ${B}${PREFIX}${R}   Build: ${B}${BUILD_TYPE}${R}   Log: ${D}${LOG_FILE}${R}"
  confirm "Proceed with build & install?" || { echo "  Aborted."; exit 0; }

  WORK_DIR="$(mktemp -d -t vsm-build.XXXXXX)"

  if [[ $SKIP_DEPS -eq 0 ]]; then
    setup_sudo
    install_deps
  else
    warn "Skipping dependency installation (--no-deps)"
    if need_root_for_prefix; then setup_sudo; fi
  fi
  [[ -z "$SUDO" && $EUID -ne 0 ]] && need_root_for_prefix && setup_sudo

  check_toolchain
  resolve_source
  ensure_kirigami_addons
  build_and_install
  check_pipewire_runtime
  finish
}

main "$@"
