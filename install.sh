#!/usr/bin/env bash
# One-step RIDDIMIZER installer for macOS.
# Downloads the newest successful build from GitHub Actions and installs the VST3.
#
#   bash -c "$(curl -fsSL https://raw.githubusercontent.com/musicbysilentone/riddimizer/main/install.sh)"
set -euo pipefail

REPO="musicbysilentone/riddimizer"
DEST="/Library/Audio/Plug-Ins/VST3"
say() { printf '\033[1;32m==>\033[0m %s\n' "$*"; }
die() { printf '\033[1;31mError:\033[0m %s\n' "$*" >&2; exit 1; }

[[ "$(uname)" == "Darwin" ]] || die "This script is for macOS. On Windows use install.ps1."

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT

# GitHub CLI is needed because build artifacts require a GitHub login.
# If it isn't installed, a temporary copy is downloaded (no Homebrew needed).
if command -v gh >/dev/null 2>&1; then
    GH=gh
else
    say "Downloading GitHub CLI (temporary copy)..."
    case "$(uname -m)" in arm64) ARCH=arm64 ;; *) ARCH=amd64 ;; esac
    URLS=$(curl -fsSL https://api.github.com/repos/cli/cli/releases/latest | grep -oE '"browser_download_url": *"[^"]+macOS[^"]+\.zip"' | sed -E 's/.*"(https[^"]+)"/\1/')
    URL=$(printf '%s\n' "$URLS" | grep -m1 universal || true)
    [[ -n "$URL" ]] || URL=$(printf '%s\n' "$URLS" | grep -m1 "_${ARCH}" || true)
    [[ -n "$URL" ]] || die "Could not find a GitHub CLI download."
    curl -fsSL "$URL" -o "$TMP/gh.zip"
    unzip -q "$TMP/gh.zip" -d "$TMP/ghcli"
    GH=$(find "$TMP/ghcli" -type f -path '*/bin/gh' | head -1)
    [[ -x "$GH" ]] || die "GitHub CLI download failed."
fi
if ! "$GH" auth status >/dev/null 2>&1; then
    say "Log in to GitHub (one time only) - a browser window will open..."
    "$GH" auth login --hostname github.com --git-protocol https --web
fi

say "Finding the newest RIDDIMIZER build..."
RUN_ID=$("$GH" run list -R "$REPO" --workflow Build --branch main --status success --limit 1 --json databaseId --jq '.[0].databaseId')
[[ -n "$RUN_ID" && "$RUN_ID" != "null" ]] || die "No successful build found."

say "Downloading build $RUN_ID..."
"$GH" run download "$RUN_ID" -R "$REPO" -n RIDDIMIZER-macOS -D "$TMP"

PKG=$(find "$TMP" -not -path "$TMP/ghcli/*" -name 'RIDDIMIZER-*-macOS-Installer.pkg' | head -1)
[[ -n "$PKG" ]] || die "Installer not found in the build."

say "Installing $(basename "$PKG") (your Mac password may be asked)..."
sudo installer -pkg "$PKG" -target /
sudo xattr -dr com.apple.quarantine "$DEST/RIDDIMIZER.vst3" 2>/dev/null || true

say "Done. RIDDIMIZER.vst3 is in $DEST - rescan plugins in your DAW."
