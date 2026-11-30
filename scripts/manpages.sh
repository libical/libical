#!/bin/bash
#
# SPDX-FileCopyrightText: Allen Winter <winter@kde.org>
# SPDX-License-Identifier: LGPL-2.1-only OR MPL-2.0
#
# A program to generate API man pages for libical using doxygen.
# Known to work with doxygen v1.18

#Exit if any undefined variable is used.
set -u
#Exit this script if it any subprocess exits non-zero.
set -e
#If any process in a pipeline fails, the return value is a failure.
set -o pipefail

# By default, the generated functions aren't documented (since the generated Doxyfile isn't used).
# To document everything, pass a generated Doxyfile on the command line.
# eg. ./scripts/manpages.sh ./build-4.1-gcc/docs/Doxyfile

# Program options:
#  -d <dir>: install the generated man pages to this directory (default is /usr/local/share/man)
#  -n <project_name>: set the project name to this (default is ical)
#  -x <project_version>: set the project version to this (default is 4)

usage="$(basename "$0") [-i <source_dir>] [-d <install_dir>] [-n <project_name>] [-x <project_version>] [Doxyfile]"

TOP=$(readlink -nf "$0")
TOP=$(dirname "$TOP")
cd "$TOP/.."
TOP=$(pwd)

source_dir="$TOP/src"
install_dir="/usr/local/share/man"
project_name="ical"
project_version="4"

while getopts "hn:x:d:i:" options; do
  case $options in
  h)
    echo "$usage"
    exit 0
    ;;
  i) source_dir=$OPTARG ;;
  d) install_dir=$OPTARG ;;
  n) project_name="$OPTARG" ;;
  x) project_version="$OPTARG" ;;
  \?)
    echo "$usage"
    exit 1
    ;;
  *)
    echo "$usage"
    exit 1
    ;;
  esac
done
shift $((OPTIND - 1))

Doxyfile="$TOP/docs/Doxyfile.cmake"
if (test $# -eq 1); then
  Doxyfile="$1"
fi
if (test $# -gt 1); then
  echo "Extra positional arguments encountered"
  echo "$usage"
  exit 0
fi

# sanity check the specified installation directory.
if (test "$install_dir" = ""); then
  echo "must specify the installation directory with the -d option. Exiting..."
  exit 1
fi
if (test ! -d "$install_dir"); then
  echo "sorry, the specified installation directory $install_dir does not exist. Exiting..."
  exit 1
fi
if (test ! -w "$install_dir"); then
  echo "sorry, you do not have write access to the specified installation directory $install_dir. Maybe try again with sudo. Exiting..."
  exit 1
fi

echo "Using Doxyfile $Doxyfile" 1>&2
cat "$Doxyfile" |
  sed "s+@PROJECT_VERSION@+$project_version+g" |
  sed "s+@PROJECT_SOURCE_DIR@+$TOP+g" |
  sed "s+@PROJECT_BINARY_DIR@.*$++g" |
  sed "s+@DOXYGEN_INPUT@+$source_dir+g" |
  sed "s+^GENERATE_HTML\s*=.*+GENERATE_HTML=NO+" |
  sed "s+^GENERATE_MAN\s*=.*+GENERATE_MAN=YES+" |
  sed "s+^MAN_OUTPUT\s*=.*+MAN_OUTPUT=$install_dir+" |
  sed "s+^MAN_EXTENSION\s*=.*+MAN_EXTENSION=.$project_name+" |
  sed "s+^MAN_LINKS\s*=.*+MAN_LINKS=YES+" |
  sed "s+^FULL_PATH_NAMES\s*=.*+FULL_PATH_NAMES=NO+" |
  sed "s+^WARN_LOGFILE\s*=.*+WARN_LOGFILE=+" |
  sed "s+^GENERATE_TAGFILE\s*=.*+GENERATE_TAGFILE=+" |
  sed "s+^SOURCE_BROWSER\s*=.*+SOURCE_BROWSER=NO+" |
  doxygen -
