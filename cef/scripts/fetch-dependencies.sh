#!/usr/bin/env bash
# Puts what the plugin is made with into cef/dependencies. Everything has a fixed version.
set -euo pipefail

IPLUG2=04619fa22e87946e4a01a95dff5b0c7fb4d91f2b
VST3_SDK=v3.8.1_build_84
CLAP=1.2.9
CLAP_HELPERS=fd5abecb9f79f7051f4397725baddd2fe7d57b7b
# CEF as the CefSharp project publishes it, from the official builds: the program, and the
# headers with the C++ library.
CEF=158.0.7
CEF_RUNTIME_SHA256=49fa6a4aab2520876c5c6de5b87b5af7f5e1eb0cc43b3cf75210a5491488e212
CEF_SDK_SHA256=0eb0d4ba2ad81d3c0fad32e7b3e6229b60c7a9bf1ea707f862c5190cff8467ec

cd "$(dirname "$0")/.."
mkdir -p dependencies
cd dependencies

# checkout <folder> <repository> <commit or tag>
checkout() {
  [ -f "$1/.fetched-$3" ] && return
  rm -rf "$1"
  git init -q "$1"
  git -C "$1" -c protocol.version=2 fetch -q --depth 1 "https://github.com/$2" "$3"
  git -C "$1" -c advice.detachedHead=false checkout -q FETCH_HEAD
  if [ "$1" = vst3sdk ]; then
    git -C "$1" remote add origin "https://github.com/$2"
    git -C "$1" submodule update -q --init --depth 1 base cmake pluginterfaces public.sdk
  fi
  touch "$1/.fetched-$3"
}

# package <folder> <NuGet package> <sha256>
package() {
  [ -f "$1/.fetched-$3" ] && return
  rm -rf "$1"
  mkdir "$1"
  curl -fsSL --retry 3 -o "$1.zip" \
    "https://api.nuget.org/v3-flatcontainer/$2/$CEF/$2.$CEF.nupkg"
  echo "$3  $1.zip" | sha256sum -c --quiet
  (cd "$1" && cmake -E tar xf "../$1.zip")
  rm "$1.zip"
  touch "$1/.fetched-$3"
}

checkout iPlug2 iPlug2/iPlug2 "$IPLUG2"
checkout vst3sdk steinbergmedia/vst3sdk "$VST3_SDK"
checkout clap free-audio/clap "$CLAP"
checkout clap-helpers free-audio/clap-helpers "$CLAP_HELPERS"
package cef-runtime chromiumembeddedframework.runtime.win-x64 "$CEF_RUNTIME_SHA256"
package cef-sdk cef.sdk "$CEF_SDK_SHA256"

# iPlug2 has one MIDI output; this gives it as many as config.h names.
git -C iPlug2 checkout -q -- IPlug
git -C iPlug2 apply ../../patches/iPlug2-midi-ports.patch

# iPlug2 looks for the plugin formats in its own folder.
for pair in vst3sdk:VST3_SDK clap:CLAP_SDK clap-helpers:CLAP_HELPERS; do
  into=iPlug2/Dependencies/IPlug/${pair#*:}
  rm -rf "$into"
  cp -r "${pair%:*}" "$into"
  rm -rf "$into/.git"
done
