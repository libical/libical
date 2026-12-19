#!/bin/bash

# SPDX-FileCopyrightText: Allen Winter <winter@kde.org>
# SPDX-License-Identifier: LGPL-2.1-only OR MPL-2.0

#Exit if any undefined variable is used.
set -u
#Exit this script if it any subprocess exits non-zero.
set -e
#If any process in a pipeline fails, the return value is a failure.
set -o pipefail

#ensure parallel builds
export MAKEFLAGS=-j4
export CMAKE_BUILD_PARALLEL_LEVEL=4

#find Java
if (test -f "/etc/fedora-release"); then
  export JAVA_HOME=/usr/lib/jvm/java-latest-openjdk
fi

if (test "$(uname -s)" = "Darwin"); then
  #needed to find homebrew's libxml2 and libffi on osx
  export PKG_CONFIG_PATH=/usr/local/opt/libffi/lib/pkgconfig:/usr/local/opt/libxml2/lib/pkgconfig
  #needed to find the homebrew installed xml2 catalog
  export XML_CATALOG_FILES=/usr/local/etc/xml/catalog
fi

##### START FUNCTIONS #####

#function HELP
# print a help message and exit
HELP() {
  echo
  echo "Usage: $(basename "$0") [OPTIONS]"
  echo
  echo "Run build tests"
  echo "Options:"
  echo " -C, --no-cmake-compat      Don't require CMake version compatibility"
  echo " -p, --no-precommit         Don't run pre-commit test"
  echo " -j, --no-cmake-latest      Don't run a test against the latest cmake"
  echo " -k, --no-krazy             Don't run any Krazy tests"
  echo " -s, --no-splint            Don't run any splint tests"
  echo " -b, --no-scan              Don't run any scan-build tests"
  echo " -t, --no-tidy              Don't run any clang-tidy tests"
  echo " -w, --no-iwyu              Don't run any include-what-you-use tests"
  echo " -y, --no-doxygen           Don't run the doxygen tests"
  echo " -c, --no-cppcheck          Don't run any cppcheck tests"
  echo " -i, --no-cpplint           Don't run any cpplint tests"
  echo " -g, --no-gcc-build         Don't run any gcc-build tests with Unix Makefiles"
  echo " -n, --no-ninja-gcc-build   Don't run any gcc build tests with ninja"
  echo " -z, --no-clang-build       Don't run any clang-build tests"
  echo " -x, --no-memc-build        Don't run any MEMCONSIST-build (memory consistency) tests"
  echo " -a, --no-asan-build        Don't run any ASAN-build (sanitize-address) tests"
  echo " -l, --no-lsan-build        Don't run any LSAN-build (sanitize-leak) tests"
  echo " -m, --no-msan-build        Don't run any MSAN-build (sanitize-memory) tests"
  echo " -d, --no-tsan-build        Don't run any TSAN-build (sanitize-threads) tests"
  echo " -u, --no-ubsan-build       Don't run any UBSAN-build (sanitize-undefined) tests"
  echo " -f, --no-gcc-analyzer      Don't run any gcc analyzers tests"
  echo " -r, --no-threadlocal-build Don't run the THREADLOCAL-build tests"
  echo " -R, --reverse              Reverse polarity on the options"
  echo " -F, --fuzz                 For the sanitizers, only test against the fuzz data"
  echo "                            (ignored by all non-sanitizer testing)"
  echo " -L, --longtest             Add long-running tests (set LIBICAL_BUILD_TESTING_LONGRUNNING)"
  echo
}

REVERSE() {
  if [[ $1 -eq 1 && $reverse -eq 0 ]] || [[ $reverse -eq 1 && $1 -eq 0 ]]; then
    echo "go"
  else
    echo
  fi
}

FILEPATTERN_EXISTS() {
  set +e
  ls "$1"* >/dev/null 2>&1
  if (test $? != 0); then
    echo "$1 not found. Please install."
    if (test $# -gt 1); then
      echo "Else disable this associated tests by passing the $2 command-line option"
    fi
    exit 1
  fi
  set -e
}

COMMAND_EXISTS() {
  set +e
  command -v "$1" >/dev/null 2>&1
  if (test $? != 0); then
    echo "$1 is not in your PATH.  Please install this program."
    if (test $# -gt 1); then
      echo "Else disable this associated tests by passing the $2 command-line option"
    fi
    exit 1
  fi
  set -e
}

#function SET_NINJA
# set cmake generator to ninja
SET_NINJA() {
  COMMAND_EXISTS "ninja"
  export CMAKE_GENERATOR=Ninja
}
UNSET_NINJA() {
  COMMAND_EXISTS "make"
  unset CMAKE_GENERATOR
}

#function SET_GCC
# setup compiling with gcc
SET_GCC() {
  COMMAND_EXISTS "gcc"
  COMMAND_EXISTS "g++"
  export CC=gcc
  export CXX=g++
}

#function SET_CLANG
# setup compiling with clang
SET_CLANG() {
  COMMAND_EXISTS "clang"
  COMMAND_EXISTS "clang++"
  export CC=clang
  export CXX=clang++
}

#function SET_BDIR:
# set the name of the build directory for the current test
# $1 = the name of the current test
SET_BDIR() {
  BDIR="$TOP/build-$1"
}

#function CHECK_WARNINGS:
# print non-whitelisted warnings found in the file and exit if there are any
# $1 = file to check
# $2 = warning keyword
# $3 = whitelist regex
CHECK_WARNINGS() {
  set +e
  declare -i numIssues
  if (test -n "$3"); then
    numIssues=$(grep -i "$2" <"$1" | grep -v "$3" | sort | uniq | wc -l | awk '{print $1}')
  else
    numIssues=$(grep -i "$2" <"$1" | sort | uniq | wc -l | awk '{print $1}')
  fi
  if (test $numIssues -gt 0); then
    echo "EXITING. $numIssues warnings encountered"
    echo
    if (test -n "$3"); then
      grep -i "$2" <"$1" | grep -v "$3" | sort | uniq
    else
      grep -i "$2" <"$1" | sort | uniq
    fi
    exit 1
  fi
  set -e
}

#function COMPILE_WARNINGS:
# print warnings found in the compile-step output
# $1 = file with the compile-stage output
COMPILE_WARNINGS() {
  whitelist='g-ir-scanner:\|better[[:space:]]use[[:space:]]\|/usr/include'
  CHECK_WARNINGS "$1" "\(warning:\|CRITICAL\)" "$whitelist"
}

#function CPPCHECK_WARNINGS:
# print warnings found in the cppcheck output
# $1 = file with the cppcheck output
CPPCHECK_WARNINGS() {
  whitelist=''
  CHECK_WARNINGS "$1" "\(warning\|error\|portability\|style\)" "$whitelist"
}

#function TIDY_WARNINGS:
# print warnings find in the clang-tidy output
# $1 = file with the clang-tidy output
TIDY_WARNINGS() {
  whitelist='g-ir-scanner:'
  CHECK_WARNINGS "$1" "warning:" "$whitelist"
}

#function SCAN_WARNINGS:
# print warnings found in the scan-build output
# $1 = file with the scan-build output
SCAN_WARNINGS() {
  whitelist='ICalGLib-4.0\.c\|ICal-4.0\.c\|g-ir-scanner:'
  CHECK_WARNINGS "$1" "warning:" "$whitelist"
}

#function DOXYGEN_WARNINGS:
# print warnings find in the doxygen log file
DOXYGEN_WARNINGS() {
  whitelist=''
  CHECK_WARNINGS "$1" "warning:" "$whitelist"
}

#function CONFIGURE:
# creates the builddir and runs CMake with the specified options
# $1 = the name of the test
# $2 = CMake options
CONFIGURE() {
  SET_BDIR "$1"
  rm -rf "$BDIR"
  mkdir "$BDIR"
  cd "$BDIR" || exit 1
  # shellcheck disable=SC2086
  eval cmake .. $2 2>&1 | tee cmake.out || exit 1
  declare -i numWarnings
  declare -i numDeprecates
  set +e
  numWarnings=$(grep -ic "cmake warning" cmake.out)
  numDeprecates=$(grep -ic "cmake deprecat" cmake.out)
  set -e
  if (test $numWarnings -gt 0 -o $numDeprecates -gt 0); then
    echo "cmake warnings encountered"
    exit 1
  fi
}

#function CLEAN:
# remove the builddir
CLEAN() {
  cd "$TOP" || exit 1
  rm -rf "$BDIR"
}

#function BUILD:
# runs a build test, where build means: configure, compile, link and run the unit tests
# $1 = the name of the test
# $2 = CMake options
BUILD() {
  cd "$TOP" || exit 1
  CONFIGURE "$1" "$2"
  cmake --build . 2>&1 | tee make.out || exit 1
  COMPILE_WARNINGS make.out
  if (test "$(uname -s)" = "Darwin"); then
    export DYLD_LIBRARY_PATH=$BDIR/lib
  else
    export LD_LIBRARY_PATH=$BDIR/lib
  fi

  # Test
  cpu_secs=60
  if [[ "$2" == *"THREAD_SANITIZER"* ]]; then
    # The builtin_timezones test takes longer in thread-sanitizer mode (that's the whole point of the test)
    cpu_secs=90
  fi
  ulimit -S -t $cpu_secs
  ctest . 2>&1 | tee make-test.out || exit 1
  ulimit -S -t unlimited

  # Check for run-time sanitizer issues
  declare -i numSanitizers
  numSanitizers=0
  logFile="$BDIR/Testing/Temporary/LastTest.log"
  if (test -e "$logFile"); then
    set +e
    numSanitizers=$(grep -ic Sanitizer "$logFile")
    set -e
  else
    echo "The LastTest.log file is missing"
    exit 1
  fi
  if (test $numSanitizers -gt 0); then
    echo "Runtime sanitizer issues were encountered.  See $logFile"
    exit 1
  fi

  CLEAN
}

#function GCC_BUILD:
# runs a build test using gcc
# $1 = the name of the test (which will have "-gcc" appended to it)
# $2 = CMake options
GCC_BUILD() {
  name="$1-gcc"
  if (test -z "$(REVERSE $rungccbuild)"); then
    echo "===== GCC BUILD TEST $1 DISABLED DUE TO COMMAND LINE OPTION ====="
    return
  fi
  COMMAND_EXISTS "gcc"
  echo "===== START GCC BUILD: $1 ======"
  SET_GCC
  BUILD "$name" "$2"
  echo "===== END GCC BUILD: $1 ======"
}

#function NINJA_GCC_BUILD:
# runs a build test using gcc using the Ninja cmake generator
# $1 = the name of the test (which will have "-ninjagcc" appended to it)
# $2 = CMake options
NINJA_GCC_BUILD() {
  name="$1-ninjagcc"
  if (test -z "$(REVERSE $runninja)"); then
    echo "===== NINJA_GCC BUILD TEST $1 DISABLED DUE TO COMMAND LINE OPTION ====="
    return
  fi
  COMMAND_EXISTS "gcc"
  echo "===== START NINJA_GCC BUILD: $1 ======"
  SET_GCC
  SET_NINJA
  BUILD "$name" "$2"
  UNSET_NINJA
  echo "===== END NINJA_GCC BUILD: $1 ======"
}

#function CLANG_BUILD:
# runs a build test using clang
# $1 = the name of the test (which will have "-clang" appended to it)
# $2 = CMake options
CLANG_BUILD() {
  name="$1-clang"
  if (test -z "$(REVERSE $runclangbuild)"); then
    echo "===== CLANG BUILD TEST $1 DISABLED DUE TO COMMAND LINE OPTION ====="
    return
  fi
  COMMAND_EXISTS "clang"
  echo "===== START CLANG BUILD: $1 ======"
  SET_CLANG
  BUILD "$name" "$2"
  echo "===== END CLANG BUILD: $1 ======"
}

#function MEMCONSIST_BUILD:
# runs a memory consistency build test
# $1 = the name of the test (which will have "-mem" appended to it)
# $2 = CMake options
MEMCONSIST_BUILD() {
  name="$1-mem"
  if (test -z "$(REVERSE $runmemcbuild)"); then
    echo "===== MEMCONSIST BUILD TEST $1 DISABLED DUE TO COMMAND LINE OPTION ====="
    return
  fi
  echo "===== START MEMCONSIST BUILD: $1 ======"
  SET_GCC
  BUILD "$name" "-DLIBICAL_DEVMODE_MEMORY_CONSISTENCY=True $2"
  echo "===== END MEMCONSIST BUILD: $1 ======"
}

#function ASAN_BUILD:
# runs an ASAN build test
# $1 = the name of the test (which will have "-asan" appended to it)
# $2 = CMake options
ASAN_BUILD() {
  name="$1-asan"
  if (test -z "$(REVERSE $runasanbuild)"); then
    echo "===== ASAN BUILD TEST $1 DISABLED DUE TO COMMAND LINE OPTION ====="
    return
  fi
  echo "===== START ASAN BUILD: $1 ======"
  FILEPATTERN_EXISTS "/usr/lib64/libasan.so" "-a"
  SET_CLANG
  #asan also does leak detection. do that in the specific leak sanitizer
  export ASAN_OPTIONS="detect_leaks=0:verify_asan_link_order=0" #link_order is needed with different ld on Fedora (like gold)
  BUILD "$name" "-DLIBICAL_DEVMODE_ADDRESS_SANITIZER=True $2"
  echo "===== END ASAN BUILD: $1 ======"
}
#function LSAN_BUILD:
# runs an LSAN build test (clang is required)
# $1 = the name of the test (which will have "-lsan" appended to it)
# $2 = CMake options
LSAN_BUILD() {
  name="$1-lsan"
  if (test -z "$(REVERSE $runlsanbuild)"); then
    echo "===== LSAN BUILD TEST $1 DISABLED DUE TO COMMAND LINE OPTION ====="
    return
  fi
  echo "===== START LSAN BUILD: $1 ======"
  FILEPATTERN_EXISTS "/usr/lib64/liblsan.so" "-l"
  SET_CLANG
  BUILD "$name" "-DLIBICAL_DEVMODE_LEAK_SANITIZER=True $2"
  echo "===== END LSAN BUILD: $1 ======"
}

#function MSAN_BUILD:
# runs an MSAN build test (clang is required)
# $1 = the name of the test (which will have "-msan" appended to it)
# $2 = CMake options
MSAN_BUILD() {
  name="$1-msan"
  if (test -z "$(REVERSE $runmsanbuild)"); then
    echo "===== MSAN BUILD TEST $1 DISABLED DUE TO COMMAND LINE OPTION ====="
    return
  fi
  echo "===== START MSAN BUILD: $1 ======"
  SET_CLANG
  BUILD "$name" "-DLIBICAL_DEVMODE_MEMORY_SANITIZER=True $2"
  echo "===== END MSAN BUILD: $1 ======"
}

#function TSAN_BUILD:
# runs a TSAN build test
# $1 = the name of the test (which will have "-tsan" appended to it)
# $2 = CMake options
TSAN_BUILD() {
  name="$1-tsan"
  if (test -z "$(REVERSE $runtsanbuild)"); then
    echo "===== TSAN BUILD TEST $1 DISABLED DUE TO COMMAND LINE OPTION ====="
    return
  fi
  echo "===== START TSAN BUILD: $1 ======"
  FILEPATTERN_EXISTS "/usr/lib64/libtsan.so" "-a"
  SET_CLANG
  BUILD "$name" "-DLIBICAL_DEVMODE_THREAD_SANITIZER=True $2"
  echo "===== END TSAN BUILD: $1 ======"
}

#function UBSAN_BUILD:
# runs a UBSAN build test
# $1 = the name of the test (which will have "-ubsan" appended to it)
# $2 = CMake options
UBSAN_BUILD() {
  name="$1-ubsan"
  if (test -z "$(REVERSE $runubsanbuild)"); then
    echo "===== UBSAN BUILD TEST $1 DISABLED DUE TO COMMAND LINE OPTION ====="
    return
  fi
  echo "===== START UBSAN BUILD: $1 ======"
  FILEPATTERN_EXISTS "/usr/lib64/libubsan.so" "-a"
  SET_CLANG
  export UBSAN_OPTIONS=allocator_release_to_os_interval_ms=500:halt_on_error=1:handle_abort=2:handle_segv=2:handle_sigbus=2:handle_sigfpe=2:handle_sigill=2:print_stacktrace=1:print_summary=1:print_suppressions=0:silence_unsigned_overflow=1:symbolize=1:use_sigaltstack=1
  export CFLAGS="-g -fno-omit-frame-pointer"
  BUILD "$name" "-DLIBICAL_DEVMODE_UNDEFINED_SANITIZER=True $2"
  unset CFLAGS
  echo "===== END UBSAN BUILD: $1 ======"
}

# function GCC_ANALYZER_BUILD:
# runs a gcc analyzer build test
# $1 = the name of the test (which will have "-gccanalyzer" appended to it)
# $2 = CMake options
function GCC_ANALYZER_BUILD() {
  name="$1-gccanalyzer"
  if (test -z "$(REVERSE $rungccanalyzer)"); then
    echo "===== GCC ANALYZER BUILD TEST $1 DISABLED DUE TO COMMAND LINE OPTION ====="
    return
  fi
  echo "===== START GCC_ANALYZER BUILD: $1 ======"
  SET_GCC
  BUILD "$name" "$2 -DLIBICAL_BUILD_TESTING=True -DLIBICAL_DEVMODE=False -DCMAKE_C_FLAGS=-fanalyzer" #TODO -DCMAKE_CXX_FLAGS=-fanalyzer
  echo "===== END GCC_ANALYZER BUILD: $1 ======"
}

#function THREADLOCAL_BUILD() {
# runs a THREADLOCAL test
# $1 = the name of the test (which will have "-threadlocal" appended to it)
# $2 = CMake options
THREADLOCAL_BUILD() {
  name="$1-threadlocal"
  if (test -z "$(REVERSE $runthreadlocalbuild)"); then
    echo "===== THREADLOCAL BUILD TEST $1 DISABLED DUE TO COMMAND LINE OPTION ====="
    return
  fi
  echo "===== START THREADLOCAL BUILD: $1 ======"
  SET_GCC
  BUILD "$name" "-DLIBICAL_DEVMODE_SYNCMODE_THREADLOCAL=True $2"
  echo "===== END THREADLOCAL BUILD: $1 ======"
}

#function CPPCHECK
# runs a cppcheck test, which means: configure, compile, link and run cppcheck
# $1 = the name of the test (which will have "-cppcheck" appended to it)
# $2 = CMake options
CPPCHECK() {
  name="$1-cppcheck"
  if (test -z "$(REVERSE $runcppcheck)"); then
    echo "===== CPPCHECK TEST $1 DISABLED DUE TO COMMAND LINE OPTION ====="
    return
  fi
  COMMAND_EXISTS "cppcheck" "-c"
  echo "===== START SETUP FOR CPPCHECK: $1 ======"

  echo "===== START CPPCHECK ======"
  cd "$TOP" || exit 1
  set +e

  echo "===== RUN CPPCHECK FOR C FILES ======"
  rm -f cppcheck-c.out
  f=$(find "$TOP/src" -name "*.c")
  f="$f $(find "$TOP/vzic" -name "*.c")"
  mkdir -p build-cppcheck-c
  # shellcheck disable=SC2086
  cppcheck --quiet \
    --cppcheck-build-dir=build-cppcheck-c \
    --language=c \
    --std=c99 \
    --force --error-exitcode=1 --inline-suppr \
    --enable=warning,performance,portability,style \
    --check-level=normal \
    --suppress-xml=cppcheck-suppressions.xml \
    --template='{file}:{line},{severity},{id},{message}' \
    -D ICAL_PACKAGE="\"x\"" \
    -D ICAL_VERSION="\"y\"" \
    -D HAVE_CONFIG_H=1 \
    -D PACKAGE_DATA_DIR="\"foo\"" \
    -D TEST_DATADIR="\"bar\"" \
    -D G_GINT64_FORMAT=\"%ld\" \
    -i "$TOP/src/Net-ICal-Libical/" \
    -i "$TOP/src/java/" \
    -i "$TOP/src/libicalss/icalssyacc.c" \
    -i "$TOP/src/libicalss/icalsslexer.c" \
    $f 2>&1 |
    tee cppcheck-c.out

  echo "===== RUN CPPCHECK FOR C++ FILES ======"
  rm -f cppcheck-cpp.out
  f=$(find "$TOP/src" -name "*.cpp")
  mkdir -p build-cppcheck-cpp
  # shellcheck disable=SC2086
  cppcheck --quiet \
    --cppcheck-build-dir=build-cppcheck-cpp \
    --language=c++ \
    --std=c++11 \
    --force --error-exitcode=1 --inline-suppr \
    --enable=warning,performance,portability,style \
    --check-level=exhaustive \
    --suppress-xml=cppcheck-suppressions.xml \
    --template='{file}:{line},{severity},{id},{message}' \
    -D ICAL_PACKAGE="\"x\"" \
    -D ICAL_VERSION="\"y\"" \
    -D HAVE_CONFIG_H=1 \
    -D PACKAGE_DATA_DIR="\"foo\"" \
    -D TEST_DATADIR="\"bar\"" \
    -I "$TOP/src/libical" \
    -I "$TOP/src/libicalss" \
    -I "$TOP/src/libicalvcal" \
    -I "$TOP/src/libicalvcard" \
    -I "$TOP/src/libical-glib" \
    -i "$TOP/src/java/" \
    -i "$TOP/src/Net-ICal-Libical/" \
    $f 2>&1 |
    tee cppcheck-cpp.out

  set -e
  CPPCHECK_WARNINGS cppcheck-c.out
  rm -f cppcheck-c.out
  CPPCHECK_WARNINGS cppcheck-cpp.out
  rm -f cppcheck-cpp.out
  CLEAN
  echo "===== END CPPCHECK: $1 ======"
}

#function SPLINT
# runs a splint test, which means: configure, compile, link and run splint
# $1 = the name of the test (which will have "-splint" appended to it
# $2 = CMake options
SPLINT() {
  name="$1-splint"
  if (test -z "$(REVERSE $runsplint)"); then
    echo "===== SPLINT TEST $1 DISABLED DUE TO COMMAND LINE OPTION ====="
    return
  fi
  COMMAND_EXISTS "splint" "-s"
  echo "===== START SETUP FOR SPLINT: $1 ======"

  #first build it
  cd "$TOP" || exit 1
  SET_GCC
  CONFIGURE "$name" "$2"
  make 2>&1 | tee make.out || exit 1

  echo "===== START SPLINT: $1 ======"
  cd "$TOP" || exit 1
  set +e
  files=$(find "$TOP/src" -name "*.c$" -o -name "*.h$" |
    # skip C++
    grep -v _cxx | grep -v /Net-ICal-Libical |
    # skip lex/yacc
    grep -v /icalssyacc | grep -v /icalsslexer |
    # skip test programs
    grep -v /test/ | grep -v /vcaltest\.c | grep -v /vctest\.c |
    # skip builddirs
    grep -v build-)
  files="$files $BDIR/src/libical/*.c $BDIR/src/libical/*.h"
  files="$files $(find "$TOP/vzic" -name "*.c$" -o -name "*.h$")"

  rm -f "splint-$name.out"
  # shellcheck disable=SC2086
  splint $files \
    -preproc \
    -standard -warnposix \
    -linelen 1000 \
    -boolcompare \
    -exportlocal \
    -nullassign \
    -nullret \
    -nullpass \
    -nullstate \
    -mustfreefresh \
    -usereleased \
    -temptrans \
    -mustfreeonly \
    -compdef \
    -compdestroy \
    -boolops \
    -predboolint \
    -observertrans \
    -globstate \
    -branchstate \
    -statictrans \
    -usedef \
    -initallelements \
    -kepttrans \
    -unqualifiedtrans \
    -noeffect \
    -immediatetrans \
    -DHAVE_CONFIG_H=1 \
    -DPACKAGE_DATA_DIR="\"foo\"" \
    -DTEST_DATADIR="\"bar\"" \
    -D"icalmemory_new_buffer"="malloc" \
    -D"icalmemory_free_buffer"="free" \
    -D"icalstrarray_free"="free" \
    -D"gmtime_r"="" \
    -D"localtime_r"="" \
    -D"nanosleep"="" \
    -D"popen"="fopen" \
    -D"pclose"="" \
    -D"setenv"="" \
    -D"strdup"="" \
    -D"strcasecmp"="strcmp" \
    -D"strncasecmp"="strncmp" \
    -D"putenv"="" \
    -D"unsetenv"="" \
    -D"tzset()"=";" \
    -DLIBICAL_ICAL_EXPORT=extern \
    -DLIBICAL_ICALSS_EXPORT=extern \
    -DLIBICAL_VCAL_EXPORT=extern \
    -DLIBICAL_VCARD_EXPORT=extern \
    -DLIBICAL_ICAL_NO_EXPORT="" \
    -DLIBICAL_ICALSS_NO_EXPORT="" \
    -DLIBICAL_VCAL_NO_EXPORT="" \
    -DLIBICAL_VCARD_NO_EXPORT="" \
    -DENOENT=1 -DENOMEM=1 -DEINVAL=1 -DSIGALRM=1 \
    "$(pkg-config glib-2.0 --cflags)" \
    "$(pkg-config libxml-2.0 --cflags)" \
    -I "$BDIR" \
    -I "$BDIR/src" \
    -I "$BDIR/src/libical" \
    -I "$BDIR/src/libicalss" \
    -I "$BDIR/src/libicalvcard" \
    -I "$BDIR/src/libical-glib" \
    -I "$TOP" \
    -I "$TOP/src" \
    -I "$TOP/src/libical" \
    -I "$TOP/src/libicalss" \
    -I "$TOP/src/libicalvcal" \
    -I "$TOP/src/libicalvcard" \
    -I "$TOP/src/libical-glib" 2>&1 |
    grep -v '[[:space:]]Location[[:space:]]unknown[[:space:]]' |
    grep -v '[[:space:]]Code[[:space:]]cannot[[:space:]]be[[:space:]]parsed.' |
    tee "splint-$name.out"
  set -e
  declare -i status
  status=${PIPESTATUS[0]}
  if (test $status -gt 0); then
    echo "Splint warnings encountered.  Exiting..."
    exit 1
  fi
  set +e
  declare -i parse
  parse=$(grep -ci "Parse Error" "splint-$name.out")
  set -e
  if (test $parse -gt 0); then
    echo "Splint parse error encountered.  Exiting..."
    exit 1
  fi
  set +e
  declare -i issues
  issues=$(grep -ci "Finished checking.*code warning" "splint-$name.out")
  if (test $issues -gt 0); then
    echo "Splint issues error encountered.  Exiting..."
    exit 1
  fi
  set +e
  CLEAN
  rm -f "splint-$name.out"
  echo "===== END SPLINT: $1 ======"
}

#function CLANGTIDY
# runs a clang-tidy test, which means: configure, compile, link and run clang-tidy
# $1 = the name of the test (which will have "-tidy" appended)
# $2 = CMake options
CLANGTIDY() {
  if (test -z "$(REVERSE $runtidy)"); then
    echo "===== CLANG-TIDY TEST $1 DISABLED DUE TO COMMAND LINE OPTION ====="
    return
  fi
  COMMAND_EXISTS "clang-tidy" "-t"
  echo "===== START CLANG-TIDY: $1 ====="
  cd "$TOP" || exit 1
  SET_CLANG
  CONFIGURE "$1-tidy" "$2 -DCMAKE_C_CLANG_TIDY=clang-tidy -DCMAKE_CXX_CLANG_TIDY=clang-tidy"
  cmake --build . 2>&1 | tee make-tidy.out || exit 1
  TIDY_WARNINGS make-tidy.out
  CLEAN
  echo "===== END CLANG-TIDY: $1 ====="
}

#function IWYU
# runs an include-what-you-use test, which means: configure, compile, link and run include-what-you-use
# $1 = the name of the test (which will have "-iwyu" appended)
# $2 = CMake options
IWYU() {
  if (test -z "$(REVERSE $runiwyu)"); then
    echo "===== INCLUDE-WHAT-YOU-USE TEST $1 DISABLED DUE TO COMMAND LINE OPTION ====="
    return
  fi
  COMMAND_EXISTS "include-what-you-use" "-w"
  echo "===== START INCLUDE-WHAT-YOU-USE: $1 ====="
  cd "$TOP" || exit 1
  SET_CLANG
  CONFIGURE "$1-iwyu" "$2 -DCMAKE_C_INCLUDE_WHAT_YOU_USE=include-what-you-use"
  cmake --build . 2>&1 | tee make-iwyu.out || exit 1
  TIDY_WARNINGS make-iwyu.out
  CLEAN
  echo "===== END INCLUDE-WHAT-YOU-USE: $1 ====="
}

#function DOXYGEN
# runs doxygen and looks for any warnings
# $1 = the name of the test (which will have "-doxy" appended)
# $2 = CMake options
DOXYGEN() {
  if (test -z "$(REVERSE $rundoxygen)"); then
    echo "===== DOXYGEN $1 DISABLED DUE TO COMMAND LINE OPTION ====="
    return
  fi
  COMMAND_EXISTS "doxygen" "-y"
  echo "===== START DOXYGEN: $1 ====="
  cd "$TOP" || exit 1
  SET_CLANG
  CONFIGURE "$1-doxy" "-DLIBICAL_BUILD_DOCS=ON $2"
  cmake --build . 2>&1 | tee make-doxygen.out || exit 1
  cmake --build . --target docs 2>&1 | tee -a make-doxygen.out || exit 1
  DOXYGEN_WARNINGS "$BDIR/doxygen.log"
  CLEAN
  echo "===== END DOXYGEN: $1 ====="
}
#function CLANGSCAN
# runs a scan-build, which means: configure, compile and link using scan-build
# $1 = the name of the test (which will have "-scan" appended)
# $2 = CMake options
CLANGSCAN() {
  if (test -z "$(REVERSE $runscan)"); then
    echo "===== SCAN-BUILD TEST $1 DISABLED DUE TO COMMAND LINE OPTION ====="
    return
  fi
  COMMAND_EXISTS "scan-build" "-b"
  echo "===== START SCAN-BUILD: $1 ====="
  cd "$TOP" || exit 1
  rm -f make-scan.out

  #configure specially with scan-build
  SET_BDIR "$1-scan"
  rm -rf "$BDIR"
  mkdir "$BDIR"
  cd "$BDIR" || exit 1
  # shellcheck disable=SC2086
  scan-build cmake .. $2 || exit 1

  scan-build make 2>&1 | tee make-scan.out || exit 1
  SCAN_WARNINGS make-scan.out
  CLEAN
  echo "===== END CLANG-SCAN: $1 ====="
}

#function CMAKELATEST
# runs the latest cmake test
# $1 = the name of the test (which will have "-cmakelatest" appended to it)
# $2 = CMake options
CMAKELATEST() {
  name="$1-cmakelatest"
  if (test -z "$(REVERSE $runcmakelatest)"); then
    echo "===== CMAKE LATEST TEST DISABLED DUE TO COMMAND LINE OPTION ====="
    return
  fi
  echo "===== START CMAKE LATEST: $1 ====="
  latestPath="/usr/local/opt/cmake-latest/bin"
  if (test ! -x $latestPath); then
    echo "Not able to find your latest cmake in $latestPath"
    echo "Maybe you need to install it into $(dirname $latestPath) (or use the -j option)"
    exit 1
  fi
  savePath=$PATH
  export PATH=$latestPath:$PATH
  cd "$TOP" || exit 1
  builddir="build-$name"
  rm -rf "$builddir"
  mkdir "$builddir" || exit 1
  cd "$builddir"
  outfile="$TOP/cmakelatest.out"
  rm -rf "$outfile"
  cmake --version
  echo "cmake $2" >&"$outfile"
  # shellcheck disable=SC2086
  cmake $2 .. 2>&1 | tee -a "$outfile"
  status=$?
  if (test $status -gt 0); then
    echo "CMake latest problems encountered.  Exiting..."
    exit 1
  fi
  export PATH=$savePath
  declare -i numWarnings
  cd "$TOP"
  set +e
  numWarnings=$(grep -ic "CMake Warning" "$outfile")
  if (test $numWarnings -gt 0); then
    echo "CMake warnings encountered:"
    grep -i "CMake Warning" "$outfile"
    exit 1
  fi
  set -e
  rm -rf "$builddir" "$outfile"
  echo "===== END CMAKE LATEST ======"
}

#function KRAZY
# runs a krazy2 test
KRAZY() {
  if (test -z "$(REVERSE $runkrazy)"); then
    echo "===== KRAZY TEST DISABLED DUE TO COMMAND LINE OPTION ====="
    return
  fi
  COMMAND_EXISTS "krazy2all" "-k"
  echo "===== START KRAZY ====="
  cd "$TOP" || exit 1
  rm -f krazy.out
  krazy2all --error-exitcode=1 2>&1 | tee krazy.out
  status=$?
  if (test $status -gt 0); then
    echo "Krazy warnings encountered.  Exiting..."
    exit 1
  fi
  rm -f krazy.out
  echo "===== END KRAZY ======"
}

#function CPPLINT
# runs cpplint
CPPLINT() {
  if (test -z "$(REVERSE $runcpplint)"); then
    echo "===== CPPLINT TEST DISABLED DUE TO COMMAND LINE OPTION ====="
    return
  fi
  COMMAND_EXISTS "cpplint" "-i"
  echo "===== START CPPLINT ====="
  cd "$TOP" || exit 1
  rm -f cpplint.out
  f=$(find "$TOP/src" -name "*.cpp" -o -name "*.hpp")
  set +e
  # shellcheck disable=SC2086
  cpplint $f 2>&1 | tee cpplint.out | grep -v "Done processing"
  declare -i cpplintIssues
  cpplintIssues=$(grep -c "Total errors found:" cpplint.out)
  if (test $cpplintIssues -gt 0); then
    exit 1
  fi
  set -e
  rm -f cpplint.out
  echo "===== END CPPLINT ======"
}

#function PRECOMMIT
# run pre-commit
PRECOMMIT() {
  if (test -z "$(REVERSE $runprecommit)"); then
    echo "===== PRECOMMIT DISABLED DUE TO COMMAND LINE OPTION ====="
    return
  fi
  COMMAND_EXISTS "pre-commit" "-p"
  echo "===== START PRECOMMIT ====="
  cd "$TOP" || exit 1
  rm -f precommit.out
  pre-commit run --all-files 2>&1 | tee precommit.out
  status=$?
  if (test $status -gt 0); then
    echo "pre-commit issues encountered.  Exiting..."
    exit 1
  fi
  rm -f precommit.out
  echo "===== END PRECOMMIT ======"
}

##### END FUNCTIONS #####

options=$(getopt -o "hCpkjsbtwycignzxalmdufrRFL" --long "help,no-cmake-compat,no-precommit,no-krazy,no-cmakelatest,no-splint,no-scan,no-tidy,no-iwyu,no-doxygen,no-cppcheck,no-cpplint,no-gcc-build,no-ninja-gcc-build,no-clang-build,no-memc-build,no-asan-build,no-lsan-build,no-msan-build,no-tsan-build,no-ubsan-build,no-gcc-analyzer,no-threadlocal-build,reverse,fuzz,longtest" -- "$@")
eval set -- "$options"

CMAKE_BY_COMMANDLINE=""
reverse=0
fuzz=0
cmakecompat=1
runprecommit=1
runkrazy=1
runcmakelatest=1
runcppcheck=1
runcpplint=1
runtidy=1
runiwyu=0 # disabled by-default. can be enabled with -Rw commandline
rundoxygen=1
runsplint=1
runscan=1
runninja=1
runclangbuild=1
rungccbuild=1
runasanbuild=1
runlsanbuild=1
runmsanbuild=1
runtsanbuild=1
runubsanbuild=1
runmemcbuild=1
rungccanalyzer=1
runthreadlocalbuild=1
while true; do
  case "$1" in
  -h | --help)
    HELP
    exit 1
    ;;
  -C | --no-cmake-compat)
    cmakecompat=0
    shift
    ;;
  -j | --no-cmakelatest)
    runcmakelatest=0
    shift
    ;;
  -k | --no-krazy)
    runkrazy=0
    shift
    ;;
  -p | --no-precommit)
    runprecommit=0
    shift
    ;;
  -c | --no-cppcheck)
    runcppcheck=0
    shift
    ;;
  -i | --no-cpplint)
    runcpplint=0
    shift
    ;;
  -t | --no-tidy)
    runtidy=0
    shift
    ;;
  -w | --no-iwyu)
    runiwyu=0
    shift
    ;;
  -y | --no-doxygen)
    rundoxygen=0
    shift
    ;;
  -b | --no-scan)
    runscan=0
    shift
    ;;
  -s | --no-splint)
    runsplint=0
    shift
    ;;
  -n | --no-ninja-gcc-build)
    runninja=0
    shift
    ;;
  -z | --no-clang-build)
    runclangbuild=0
    shift
    ;;
  -g | --no-gcc-build)
    rungccbuild=0
    shift
    ;;
  -a | --no-asan-build)
    runasanbuild=0
    shift
    ;;
  -l | --no-lsan-build)
    runlsanbuild=0
    shift
    ;;
  -m | --no-msan-build)
    runmsanbuild=0
    shift
    ;;
  -d | --no-tsan-build)
    runtsanbuild=0
    shift
    ;;
  -u | --no-ubsan-build)
    runubsanbuild=0
    shift
    ;;
  -x | --no-memc-build)
    runmemcbuild=0
    shift
    ;;
  -f | --no-gcc-analyzer)
    rungccanalyzer=0
    shift
    ;;
  -r | --no-threadlocal-build)
    runthreadlocalbuild=0
    shift
    ;;
  -R | --reverse)
    reverse=1
    shift
    ;;
  -F | --fuzz)
    fuzz=1
    shift
    ;;
  -L | --longtest)
    CMAKE_BY_COMMANDLINE="$CMAKE_BY_COMMANDLINE -DLIBICAL_BUILD_TESTING_LONGRUNNING=True"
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

#MAIN
TOP=$(dirname "$0")
cd "$TOP" || exit 1
cd ..
TOP=$(pwd)
BDIR=""

COMMAND_EXISTS "cmake"
#use minimum cmake version unless the --no-cmake-compat option is specified
if (test $cmakecompat -eq 1); then
  if (test ! -e "$TOP/CMakeLists.txt"); then
    echo "Unable to locate the project top-level CMakeLists.txt.  Fix me"
    exit 1
  fi
  # read the min required CMake version from the top-level CMake file
  # shellcheck disable=SC2086
  minCMakeVers=$(grep -i cmake_minimum_required $TOP/CMakeLists.txt | grep VERSION | sed 's/^.*VERSION\s*//' | cut -d. -f1-2 | sed 's/\s*).*$//' | awk '{print $NF}')
  # adjust PATH
  X=$(echo "$minCMakeVers" | cut -d. -f1)
  Y=$(echo "$minCMakeVers" | cut -d. -f2)
  if (test -z "$X" -o -z "$Y"); then
    echo "Bad CMake version encountered in the $TOP/CMakeLists.txt"
    exit 1
  fi
  Z=$(echo "$minCMakeVers" | cut -d. -f3)
  if (test -z "$Z"); then
    minCMakeVers="$minCMakeVers.0"
  fi
  export PATH=/usr/local/opt/cmake-$minCMakeVers/bin:$PATH
  # check the version
  set +e
  declare -i isCMakeVersion
  isCMakeVersion=$(cmake --version | head -1 | grep -c "$minCMakeVers")
  if (test $isCMakeVersion -ne 1); then
    echo "Not using cmake version $minCMakeVers"
    echo "Maybe you need to install it into /usr/local/opt/cmake-$minCMakeVers (or use the -C option)"
    exit 1
  fi
  set -e
fi

#use non-Ninja cmake generator by-default
UNSET_NINJA

# set any extra CMake options required by the command line options
STRICT="--warn-uninitialized -Werror=dev"
DEFCMAKEOPTS="-DCMAKE_BUILD_TYPE=Release $CMAKE_BY_COMMANDLINE -DNDEBUG=1"
# disable optional dependencies on purpose to test fallback code paths
DISABLECHECKOPTS="-DCMAKE_DISABLE_FIND_PACKAGE_ICU=True -DCMAKE_DISABLE_FIND_PACKAGE_Iconv=True"

CMAKEOPTS="$STRICT -DLIBICAL_BUILD_VZIC=True -DLIBICAL_DEVMODE=True -DLIBICAL_GOBJECT_INTROSPECTION=False -DLIBICAL_GLIB=False -DLIBICAL_BUILD_DOCS=False $CMAKE_BY_COMMANDLINE"
UUCCMAKEOPTS="$CMAKEOPTS $DISABLECHECKOPTS"
TZCMAKEOPTS="$CMAKEOPTS -DLIBICAL_ENABLE_BUILTIN_TZDATA=True"
LTOCMAKEOPTS="$CMAKEOPTS -DCMAKE_INTERPROCEDURAL_OPTIMIZATION=True"

GLIBOPTS="$STRICT -DLIBICAL_DEVMODE=True -DLIBICAL_GLIB=True -DLIBICAL_GOBJECT_INTROSPECTION=True -DLIBICAL_ENABLE_BUILTIN_TZDATA=OFF -DLIBICAL_GLIB_VAPI=ON $CMAKE_BY_COMMANDLINE"

FUZZOPTS="$STRICT -DLIBICAL_DEVMODE=True -DLIBICAL_BUILD_TESTING_BIGFUZZ=True $CMAKE_BY_COMMANDLINE"
UUCFUZZOPTS="$FUZZOPTS $DISABLECHECKOPTS"

TOOLCHAIN="-DCMAKE_TOOLCHAIN_FILE=$TOP/cmake/Toolchain-Linux-GCC-i686.cmake -DCMAKE_C_FLAGS= -DCMAKE_CXX_FLAGS="
STATIC_OPTS="-DLIBICAL_STATIC=TRUE -DLIBICAL_JAVA_BINDINGS=False -DLIBICAL_GOBJECT_INTROSPECTION=False -DLIBICAL_GLIB=False -DLIBICAL_BUILD_DOCS=False"

#Static code checkers
STATICCCHECKOPTS="\
-DCMAKE_BUILD_TYPE=Debug \
-DLIBICAL_CXX_BINDINGS=True \
-DLIBICAL_ENABLE_BUILTIN_TZDATA=True \
-DLIBICAL_GLIB=True \
-DLIBICAL_GOBJECT_INTROSPECTION=True \
-DLIBICAL_GLIB_VAPI=True \
-DLIBICAL_GLIB_BUILD_DOCS=True \
-DLIBICAL_BUILD_TESTING=True \
-DLIBICAL_BUILD_EXAMPLES=True \
-DLIBICAL_BUILD_VZIC=True \
"
UUCSTATICCCHECKOPTS="$STATICCCHECKOPTS $DISABLECHECKOPTS"

PRECOMMIT
KRAZY
cmakelatestOptions="-Wuninitialized -Wunused_cli -Wauthor -Winstall_absolute_destination -Wdeprecated"
CMAKELATEST test "$cmakelatestOptions $STATICCCHECKOPTS"
CMAKELATEST testcross "$cmakelatestOptions $STATICCCHECKOPTS $TOOLCHAIN"
CPPLINT test "$STATICCCHECKOPTS"
SPLINT test "$STATICCCHECKOPTS"
SPLINT testuuc "$UUCSTATICCCHECKOPTS"
CLANGSCAN test "$STATICCCHECKOPTS"
CLANGSCAN testuuc "$UUCSTATICCCHECKOPTS"
CLANGTIDY test "$STATICCCHECKOPTS"
CLANGTIDY testuuc "$UUCSTATICCCHECKOPTS"
IWYU test "$STATICCCHECKOPTS"
DOXYGEN test "$STATICCCHECKOPTS"
CPPCHECK test "$STATICCCHECKOPTS"

#GCC based build tests, with non-Ninja
GCC_BUILD testgcc1 "$DEFCMAKEOPTS"
GCC_BUILD testgcc2 "$CMAKEOPTS"
GCC_BUILD testgcc3 "$UUCCMAKEOPTS"
GCC_BUILD testgcc4lto "$LTOCMAKEOPTS"
GCC_BUILD testgcc4glib "$GLIBOPTS"
GCC_BUILD testgccnocxx "$CMAKEOPTS -DLIBICAL_CXX_BINDINGS=off -DLIBICAL_JAVA_BINDINGS=off"
if (test "$(uname -s)" = "Linux"); then
  # Fedora: dnf install libstdc++-*.i686 glibc-*.i686 libgcc.i686 libdb-devel.i686
  CMAKEOPTS_NONSTRICT="-DLIBICAL_DEVMODE=True -DLIBICAL_GOBJECT_INTROSPECTION=False -DLIBICAL_GLIB=False -DLIBICAL_BUILD_DOCS=False"
  GCC_BUILD testgcc1cross "$TOOLCHAIN $CMAKEOPTS_NONSTRICT -DLIBICAL_JAVA_BINDINGS=False"
fi
GCC_BUILD testgcc1builtin "-DLIBICAL_ENABLE_BUILTIN_TZDATA=True"
GCC_BUILD testgcc2builtin "$TZCMAKEOPTS"

#GCC based static build tests, with non-Ninja
GCC_BUILD testgcc1static "$DEFCMAKEOPTS $STATIC_OPTS"
GCC_BUILD testgcc2static "$CMAKEOPTS $STATIC_OPTS"
GCC_BUILD testgcc3static "$UUCCMAKEOPTS $STATIC_OPTS"
GCC_BUILD testgcc4static-lto "$LTOCMAKEOPTS $STATIC_OPTS"
#GCC_BUILD testgcc4static-glib "$GLIBOPTS $STATIC_OPTS"
GCC_BUILD testgcc5static-nocxx "$CMAKEOPTS -DLIBICAL_JAVA_BINDINGS=False -DLIBICAL_CXX_BINDINGS=off -DLIBICAL_JAVA_BINDINGS=off -DLIBICAL_STATIC=True"
if (test "$(uname -s)" = "Linux"); then
  # Fedora: dnf install libstdc++-*.i686 glibc-*.i686 libgcc.i686 libdb-devel.i686
  CMAKEOPTS_NONSTRICT="-DLIBICAL_DEVMODE=True -DLIBICAL_GOBJECT_INTROSPECTION=False -DLIBICAL_GLIB=False -DLIBICAL_BUILD_DOCS=False"
  GCC_BUILD testgcc1static-cross "$TOOLCHAIN $CMAKEOPTS_NONSTRICT $STATIC_OPTS"
fi
GCC_BUILD testgcc1static-builtin "-DLIBICAL_ENABLE_BUILTIN_TZDATA=True $STATIC_OPTS"
GCC_BUILD testgcc2static-builtin "$TZCMAKEOPTS $STATIC_OPTS"

#GCC based build tests, with Ninja
NINJA_GCC_BUILD testninjagcc1 "$DEFCMAKEOPTS"
NINJA_GCC_BUILD testninjagcc2 "-DLIBICAL_GLIB=True"
NINJA_GCC_BUILD testninjagcc3 "-DLIBICAL_GLIB_VAPI=ON"
NINJA_GCC_BUILD testninjagcc4 "-DLIBICAL_GLIB_BUILD_DOCS=False"
NINJA_GCC_BUILD testninjagcc5 ""
NINJA_GCC_BUILD testninjagcc6 "-DLIBICAL_GOBJECT_INTROSPECTION=False -DLIBICAL_GLIB_BUILD_DOCS=False"

#GCC based static build tests, with Ninja
NINJA_GCC_BUILD testninjagcc1static "$DEFCMAKEOPTS $STATIC_OPTS"
NINJA_GCC_BUILD testninjagcc2static "-DLIBICAL_GLIB=True $STATIC_OPTS"
#NINJA_GCC_BUILD testninjagcc3static "-DLIBICAL_GLIB_VAPI=ON  $STATIC_OPTS"
NINJA_GCC_BUILD testninjagcc4static "-DLIBICAL_GLIB_BUILD_DOCS=False $STATIC_OPTS"
NINJA_GCC_BUILD testninjagcc5static "$STATIC_OPTS"
NINJA_GCC_BUILD testninjagcc6static "-DLIBICAL_GOBJECT_INTROSPECTION=False -DLIBICAL_GLIB_BUILD_DOCS=False $STATIC_OPTS"

# Clang based build tests
CLANG_BUILD testclang1 "$DEFCMAKEOPTS"
CLANG_BUILD testclang2 "$CMAKEOPTS"
CLANG_BUILD testclang3 "$UUCCMAKEOPTS"
CLANG_BUILD testclang4lto "$LTOCMAKEOPTS"
CLANG_BUILD testclang4glib "$GLIBOPTS"
if (test "$(uname -s)" = "Linux"); then
  # Fedora: dnf install libstdc++-*.i686 glibc-*.i686 libgcc.i686 libdb-devel.i686
  CMAKEOPTS_NONSTRICT="-DLIBICAL_DEVMODE=True -DLIBICAL_GOBJECT_INTROSPECTION=False -DLIBICAL_GLIB=False -DLIBICAL_BUILD_DOCS=False"
  CLANG_BUILD testclang1cross "$TOOLCHAIN $CMAKEOPTS_NONSTRICT -DLIBICAL_JAVA_BINDINGS=off"
fi

#Memory consistency check
if (test $fuzz -eq 0); then
  MEMCONSIST_BUILD test1memc ""
  MEMCONSIST_BUILD test2memc "$CMAKEOPTS"
  MEMCONSIST_BUILD test3memc "$TZCMAKEOPTS"
  MEMCONSIST_BUILD test4memc "$UUCCMAKEOPTS"
  MEMCONSIST_BUILD test5memc "$GLIBOPTS"
fi
MEMCONSIST_BUILD test6memc "$FUZZOPTS"
MEMCONSIST_BUILD test7memc "$UUCFUZZOPTS"

#Address sanitizer
ASAN_DISABLE="-DLIBICAL_JAVA_BINDINGS=OFF"
if (test $fuzz -eq 0); then
  ASAN_BUILD test1asan "$DEFCMAKEOPTS $ASAN_DISABLE"
  ASAN_BUILD test2asan "$CMAKEOPTS $ASAN_DISABLE"
  ASAN_BUILD test3asan "$TZCMAKEOPTS $ASAN_DISABLE"
  ASAN_BUILD test4asan "$UUCCMAKEOPTS $ASAN_DISABLE"
  ASAN_BUILD test5asan "$GLIBOPTS $ASAN_DISABLE"
fi
ASAN_BUILD test6asan "$FUZZOPTS $ASAN_DISABLE"
ASAN_BUILD test6asanstatic "$FUZZOPTS $ASAN_DISABLE $STATIC_OPTS"
ASAN_BUILD test7asan "$UUCFUZZOPTS $ASAN_DISABLE"

#Leak sanitizer
#libical-glib tests fail lsan
LSAN_DISABLE="-DLIBICAL_JAVA_BINDINGS=OFF -DLIBICAL_GLIB_VAPI=OFF -DLIBICAL_GOBJECT_INTROSPECTION=False -DLIBICAL_GLIB=False -DLIBICAL_BUILD_DOCS=False -DLIBICAL_BUILD_VZIC=OFF"
if (test $fuzz -eq 0); then
  LSAN_BUILD test1lsan "$DEFCMAKEOPTS $LSAN_DISABLE"
  LSAN_BUILD test2lsan "$CMAKEOPTS $LSAN_DISABLE"
  LSAN_BUILD test3lsan "$TZCMAKEOPTS $LSAN_DISABLE"
  LSAN_BUILD test4lsan "$UUCCMAKEOPTS $LSAN_DISABLE"
  LSAN_BUILD test5lsan "$GLIBOPTS $LSAN_DISABLE"
fi
LSAN_BUILD test6lsan "$FUZZOPTS $LSAN_DISABLE"
LSAN_BUILD test7lsan "$UUCFUZZOPTS $LSAN_DISABLE"

#Memory sanitizer
# currently MSAN fails inside libicu and also isn't working with std:stringstreams properly
MSAN_DISABLE="-DCMAKE_DISABLE_FIND_PACKAGE_ICU=True -DLIBICAL_CXX_BINDINGS=False -DLIBICAL_JAVA_BINDINGS=OFF -DLIBICAL_GLIB_VAPI=OFF -DLIBICAL_GOBJECT_INTROSPECTION=False -DLIBICAL_GLIB=False -DLIBICAL_BUILD_DOCS=False -DLIBICAL_BUILD_VZIC=OFF"
if (test $fuzz -eq 0); then
  MSAN_BUILD test1msan "$DEFCMAKEOPTS $MSAN_DISABLE"
  MSAN_BUILD test2msan "$CMAKEOPTS $MSAN_DISABLE"
  MSAN_BUILD test3msan "$TZCMAKEOPTS $MSAN_DISABLE"
  MSAN_BUILD test4msan "$UUCCMAKEOPTS $MSAN_DISABLE"
  MSAN_BUILD test5msan "$GLIBOPTS $MSAN_DISABLE"
fi
MSAN_BUILD test6msan "$FUZZOPTS $MSAN_DISABLE"
MSAN_BUILD test7msan "$UUCFUZZOPTS $MSAN_DISABLE"

#Thread sanitizer
#libical-glib tests fail tsan with /lib64/libtsan.so.2: cannot allocate memory in static TLS block
TSAN_DISABLE="-DLIBICAL_JAVA_BINDINGS=OFF -DLIBICAL_GLIB_VAPI=OFF -DLIBICAL_GOBJECT_INTROSPECTION=False -DLIBICAL_GLIB=False -DLIBICAL_BUILD_DOCS=False"
if (test $fuzz -eq 0); then
  TSAN_BUILD test1tsan "$DEFCMAKEOPTS $TSAN_DISABLE"
  TSAN_BUILD test2tsan "$CMAKEOPTS $TSAN_DISABLE"
  TSAN_BUILD test3tsan "$TZCMAKEOPTS $TSAN_DISABLE"
  TSAN_BUILD test4tsan "$UUCCMAKEOPTS $TSAN_DISABLE"
  TSAN_BUILD test5tsan "$GLIBOPTS $TSAN_DISABLE"
fi
TSAN_BUILD test6tsan "$FUZZOPTS $TSAN_DISABLE"
TSAN_BUILD test7tsan "$UUCFUZZOPTS $TSAN_DISABLE"

#Undefined sanitizer
if (test $fuzz -eq 0); then
  UBSAN_BUILD test1ubsan "$DEFCMAKEOPTS"
  UBSAN_BUILD test2ubsan "$CMAKEOPTS"
  UBSAN_BUILD test3ubsan "$TZCMAKEOPTS"
  UBSAN_BUILD test4ubsan "$UUCCMAKEOPTS"
  UBSAN_BUILD test5ubsan "$GLIBOPTS"
fi
UBSAN_BUILD test6ubsan "$FUZZOPTS"
UBSAN_BUILD test6ubsanstatic "$FUZZOPTS $STATIC_OPTS"
UBSAN_BUILD test7ubsan "$UUCFUZZOPTS"

#gcc analyzer
if (test $fuzz -eq 0); then
  GCC_ANALYZER_BUILD test1gccan "$DEFCMAKEOPTS"
  GCC_ANALYZER_BUILD test2gccan "$CMAKEOPTS"
  GCC_ANALYZER_BUILD test3gccan "$TZCMAKEOPTS"
  GCC_ANALYZER_BUILD test4gccan "$UUCCMAKEOPTS"
  GCC_ANALYZER_BUILD test5gccan "$GLIBOPTS"
fi
GCC_ANALYZER_BUILD test6gccan "$FUZZOPTS"
GCC_ANALYZER_BUILD test7gccan "$UUCFUZZOPTS"

#Threadlocal
if (test $fuzz -eq 0); then
  THREADLOCAL_BUILD test1threadlocal "$DEFCMAKEOPTS"
  THREADLOCAL_BUILD test2threadlocal "$CMAKEOPTS"
  THREADLOCAL_BUILD test3threadlocal "$TZCMAKEOPTS"
  THREADLOCAL_BUILD test4threadlocal "$UUCCMAKEOPTS"
  THREADLOCAL_BUILD test5threadlocal "$GLIBOPTS"
fi
THREADLOCAL_BUILD test6threadlocal "$FUZZOPTS"
THREADLOCAL_BUILD test7threadlocal "$UUCFUZZOPTS"

echo "ALL TESTS COMPLETED SUCCESSFULLY"
