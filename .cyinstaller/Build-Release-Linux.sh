#!/usr/bin/env bash
set -euo pipefail

if (( $# < 4 || $# > 5 )); then
    echo 'Usage: bash .cyinstaller/Build-Release-Linux.sh BUILD CYINSTALLER_SOURCE ENGINE_BIN OUTPUT [PREVIOUS_UPDATE]' >&2
    exit 2
fi

script_dir=$(cd -- "$(dirname -- "$0")" && pwd -P)
project=$(cd -- "$script_dir/.." && pwd -P)
build=$(realpath -e -- "$1")
source=$(realpath -e -- "$2")
engine=$(realpath -e -- "$3")
output=$(realpath -m -- "$4")
manifest=${CYBINARYLAB_INSTALLER_MANIFEST:-"$script_dir/cyinstaller.json"}
if [[ -d "$output" ]] && [[ -n "$(find "$output" -mindepth 1 -maxdepth 1 -print -quit)" ]]; then
    echo 'Use a new, empty output directory to avoid stale release files.' >&2
    exit 2
fi

if [[ ! -x "$engine/cyinstall" || ! -x "$engine/cyinstall-ui" ]]; then
    echo 'Use a matching CyInstaller CLI and UI in the same directory.' >&2
    exit 2
fi

cmake "-DMANIFEST=$manifest" -P "$script_dir/Validate-Layout.cmake"
"$engine/cyinstall" manifest validate "$manifest"
stage=$(mktemp -d "${TMPDIR:-/tmp}/cybinarylab-release.XXXXXXXX")
trap 'rm -rf -- "$stage"' EXIT
cmake --install "$build" --config Release --prefix "$stage/install"

payload="$stage/payload"
mkdir -p "$payload"
cp -a -- "$stage/install/"{bin,LICENCES,share} "$payload/"
cp -a -- "$source/licenses" "$payload/LICENCES/CyInstaller"
cp -- "$source/LICENSE" "$payload/LICENCES/CyInstaller/CyInstaller-MIT.txt"

version=$("$payload/bin/CyBinaryLab" --version)
if [[ ! "$version" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then
    echo 'Cannot read the application version from the staged executable.' >&2
    exit 2
fi

args=(release --manifest "$manifest" --changelog "$project/CHANGELOG.md" --app-dir "$payload"
    --version "$version" --platform linux-x64 --out "$stage/release" --no-websetup)
if (( $# == 5 )); then
    args+=(--previous "$(realpath -e -- "$5")")
fi
"$engine/cyinstall" "${args[@]}"
# Build Debian files on a POSIX filesystem, including when output is on a WSL Windows mount.
mkdir -p -- "$output"
cp -a -- "$stage/release/." "$output/"
