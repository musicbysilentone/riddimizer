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

# GitHub CLI is needed because build artifacts require a GitHub login.
if ! command -v gh >/dev/null 2>&1; then
    command -v brew >/dev/null 2>&1 || die "Install Homebrew first: https://brew.sh"
    say "Installing GitHub CLI (gh)..."
    brew install gh
fi
if ! gh auth status >/dev/null 2>&1; then
    say "Log in to GitHub (one time only)..."
    gh auth login --hostname github.com --git-protocol https --web
fi

say "Finding the newest RIDDIMIZER build..."
RUN_ID=$(gh run list -R "$REPO" --workflow Build --branch main --status success --limit 1 --json databaseId --jq '.[0].databaseId')
[[ -n "$RUN_ID" && "$RUN_ID" != "null" ]] || die "No successful build found."

TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
say "Downloading build $RUN_ID..."
gh run download "$RUN_ID" -R "$REPO" -n RIDDIMIZER-macOS -D "$TMP"

PKG=$(find "$TMP" -name 'RIDDIMIZER-*-macOS-Installer.pkg' | head -1)
[[ -n "$PKG" ]] || die "Installer not found in the build."

say "Installing $(basename "$PKG") (your Mac password may be asked)..."
sudo installer -pkg "$PKG" -target /
sudo xattr -dr com.apple.quarantine "$DEST/RIDDIMIZER.vst3" 2>/dev/null || true

say "Done. RIDDIMIZER.vst3 is in $DEST - rescan plugins in your DAW."
