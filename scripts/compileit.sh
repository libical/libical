#!/bin/bash

# SPDX-FileCopyrightText: Allen Winter <winter@kde.org>
# SPDX-License-Identifier: LGPL-2.1-only OR MPL-2.0

#Exit if any undefined variable is used.
set -u
#Exit this script if it any subprocess exits non-zero.
set -e
#If any process in a pipeline fails, the return value is a failure.
set -o pipefail

USAGE() {
  echo
  echo "$(basename "$0"): Build the current branch"
  echo
  echo "Usage: $(basename "$0") [OPTIONS]"
  echo "where OPTIONS are:"
  echo " -h, --help    print this help message"
  echo " -s, --static  build statically"
  echo " -n, --nowipe  don't wipe the installation"
  exit 1
}

options=$(getopt -o "hsn" --long "help,static,nowipe" -- "$@")
eval set -- "$options"
staticBuild=0
wipeBuild=1
while true; do
  case "$1" in
  -h | --help)
    USAGE
    ;;
  -s | --static)
    staticBuild=1
    shift
    ;;
  -n | --nowipe)
    wipeBuild=0
    shift
    ;;
  --)
    shift
    break
    ;;
  *)
    echo "Internal error!"
    exit 1
    ;;
  esac
done

TOP=$(readlink -nf "$0")
TOP=$(dirname "$TOP")
cd "$TOP/.."
TOP=$(pwd)
BRANCH=$(git symbolic-ref -q --short HEAD || git describe --tags --exact-match)
BRANCH=$(echo "$BRANCH" | awk -F/ '{print $NF}')
BDIR="$TOP/build-$BRANCH-gcc"
INSTALLDIR="$HOME/tmp/libical-$BRANCH"

#use Clang
export CC=clang
export CXX=clang++

#find Java
# (for now we no longer build the java bindings because the sanitizers will fail on java code)
if (test -f "/etc/fedora-release"); then
  WITH_JAVA=0
  export JAVA_HOME=/usr/lib/jvm/java-latest-openjdk
fi
export ASAN_OPTIONS="verify_asan_link_order=0" #link_order is needed with different ld on Fedora (like gold)

CMAKE_STRICT=""
CMAKE_VERSION4_OPTIONS=""
if (test "$BRANCH" != "3.0"); then
  CMAKE_STRICT="--warn-uninitialized -Werror=dev"
  CMAKE_VERSION4_OPTIONS="\
    -DLIBICAL_DEVMODE=ON \
    -DLIBICAL_DEVMODE_MEMORY_CONSISTENCY=ON \
    -DLIBICAL_DEVMODE_ADDRESS_SANITIZER=ON \
    -DLIBICAL_DEVMODE_LEAK_SANITIZER=ON \
    -DLIBICAL_DEVMODE_UNDEFINED_SANITIZER=ON \
    -DLIBICAL_DEVMODE_SYNCMODE_THREADLOCAL=ON \
    -DLIBICAL_BUILD_VZIC=OFF \
  "
fi

if (test "$(uname -s)" = "Darwin"); then
  export XML_CATALOG_FILES=/usr/local/etc/xml/catalog
fi

if (test $staticBuild -eq 0); then
  rm -rf "$BDIR"
  mkdir -p "$BDIR" &&
    cd "$BDIR"
  # shellcheck disable=SC2086,SC2226
  cmake -S .. \
    $CMAKE_STRICT \
    -G Ninja \
    -DCMAKE_BUILD_TYPE=Debug \
    -DLIBICAL_STATIC=OFF \
    -DLIBICAL_ENABLE_BUILTIN_TZDATA=OFF \
    -DLIBICAL_BUILD_TESTING=ON \
    -DLIBICAL_BUILD_DOCS=ON \
    -DLIBICAL_BUILD_EXAMPLES=ON \
    -DLIBICAL_CXX_BINDINGS=ON \
    -DLIBICAL_JAVA_BINDINGS=$WITH_JAVA \
    -DLIBICAL_GOBJECT_INTROSPECTION=ON \
    -DLIBICAL_GLIB_VAPI=ON \
    -DLIBICAL_GLIB_BUILD_DOCS=ON \
    $CMAKE_VERSION4_OPTIONS \
    -DLIBICAL_BUILD_TESTING_BIGFUZZ=ON \
    -DCMAKE_INSTALL_PREFIX="$INSTALLDIR" &&
    (cd "$TOP" && ln -sf "$BDIR/compile_commands.json") &&
    ninja --verbose &&
    ninja test &&
    ninja install &&
    ninja docs &&
    ninja build-book
  if (test $? -ne 0); then exit; fi
  if (test $wipeBuild -eq 1); then
    ninja uninstall && rm -rf "$INSTALLDIR"
  fi
  # check for runtime sanitizer issues
  declare -i issues
  issues=0
  logFile="$BDIR/Testing/Temporary/LastTest.log"
  if (test -e "$logFile"); then
    issues=$(grep -ic Sanitizer "$logFile")
  else
    echo "The LastTest.log file is missing"
    exit 1
  fi
  if (test $issues -gt 0); then
    echo "Runtime sanitizer issues were encountered.  See $logFile"
    exit 1
  fi
  # check for doxygen issues
  logFile="$BDIR/doxygen.log"
  if (test -s "$logFile"); then
    echo "Doxygen issues were encountered. See $logFile"
    exit 1
  fi
else #static build
  BDIR="$BDIR-static"
  INSTALLDIR="$INSTALLDIR-static"

  #rm -rf "$BDIR"
  mkdir -p "$BDIR" &&
    cd "$BDIR"
  # shellcheck disable=SC2086,SC2226
  cmake -S .. \
    -G Ninja \
    -DCMAKE_BUILD_TYPE=Debug \
    -DLIBICAL_STATIC=ON \
    -DLIBICAL_BUILD_TESTING=ON \
    -DLIBICAL_BUILD_DOCS=ON \
    -DLIBICAL_BUILD_EXAMPLES=ON \
    -DLIBICAL_CXX_BINDINGS=ON \
    -DLIBICAL_JAVA_BINDINGS=$WITH_JAVA \
    -DLIBICAL_GOBJECT_INTROSPECTION=OFF \
    -DLIBICAL_GLIB_VAPI=OFF \
    -DLIBICAL_GLIB_BUILD_DOCS=OFF \
    $CMAKE_VERSION4_OPTIONS \
    -DLIBICAL_BUILD_TESTING_BIGFUZZ=ON \
    -DCMAKE_INSTALL_PREFIX="$INSTALLDIR" &&
    (cd "$TOP" && ln -sf "$BDIR/compile_commands.json") &&
    ninja --verbose &&
    ninja test &&
    ninja install &&
    ninja docs &&
    ninja build-book
  if (test $? -ne 0); then exit; fi
  if (test $wipeBuild -eq 1); then
    ninja uninstall && rm -rf "$INSTALLDIR"
  fi
fi
