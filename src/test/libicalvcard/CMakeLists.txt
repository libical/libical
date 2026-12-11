# SPDX-FileCopyrightText: 2022, Fastmail Pty. Ltd. (https://fastmail.com)
# SPDX-License-Identifier: LGPL-2.1-only OR MPL-2.0

include(CTest)

#macro to build (but do not create a test)
macro(vcbuildme _name _srcs)
  set(
    include_directories
    ${PROJECT_BINARY_DIR}
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_BINARY_DIR}/src
    ${PROJECT_SOURCE_DIR}/src/libical
    ${PROJECT_BINARY_DIR}/src/libical
    ${PROJECT_SOURCE_DIR}/src/libicalvcard
    ${PROJECT_BINARY_DIR}/src/libicalvcard
    ${PROJECT_SOURCE_DIR}/src/test
  )
  list(
    APPEND add_definitions
    ${LIBICAL_C_DEFINITIONS}
    ${LIBICAL_TESTING_C_DEFINITIONS}
  )
  add_executable(${_name} ${_srcs})
  add_dependencies(${_name} icalvcard)
  target_compile_definitions(${_name} PRIVATE ${add_definitions})
  target_include_directories(${_name} PRIVATE ${include_directories})
  target_link_libraries(${_name} icalvcard)
endmacro()

# Build the test and add the test, making sure the test properties are set
macro(vctestme _name _srcs)
  vcbuildme(${_name} "${_srcs}")
  add_test(NAME ${_name} COMMAND ${_name})
  setprops(${_name})
endmacro()

vctestme(vcard_construct vcard_test.c)
vctestme(vcard_encode vcard_test_encode.c)

set(fuzz_sources)
if(LIBICAL_DEVMODE_MEMORY_CONSISTENCY)
  set(
    fuzz_sources
    ${PROJECT_SOURCE_DIR}/src/test/regression.h
    ${PROJECT_SOURCE_DIR}/src/test/regression-utils.c
    ${PROJECT_SOURCE_DIR}/src/test/test-malloc.c
  )
endif()
set(
  fuzz1_SRCS
  vcardcomponent_fuzz1.c
  ${fuzz_sources}
)
vcbuildme(vcardcomponent_fuzz1 "${fuzz1_SRCS}")

if(LIBICAL_BUILD_TESTING_BIGFUZZ)
  list(
    APPEND FUZZ_FILES
    479882034 # MSAN abrt
    479882034a # ASAN unknown read
    479881583 # ASAN cpu timeout exceeds 60s
    480258833 # MSAN floating-point exception
    481458325 # MSAN Use-of-uninitialized value
    485387226 # Null-dereference READ
    # TODO: 485932113 # ASAN Heap-use-after-free
    486715154 # ASAN Heap_buffer-overflow WRITE 8
    487903131 # ASAN Stack-overflow _parse_vcard
    488416219 # ASAN Stack-overflow
    505903588 # MSAN Use-of-uninitialized value
    523004109 # out-of-memory
    564162771 # UBSAN cpu time-out exceeds 60s
    591290792 # ASAN cpu time-out exceeds 60s
  )
  if(LIBICAL_BUILD_TESTING_LONGRUNNING)
    list(
      APPEND FUZZ_FILES
      488194780 # UBSAN cpu timeout exceeds 60s
    )
  endif()

  foreach(fuzztest ${FUZZ_FILES})
    add_test(
      NAME vcfuzz1test${fuzztest}
      COMMAND
        vcardcomponent_fuzz1 "${PROJECT_SOURCE_DIR}/test-data/vcardfuzz${fuzztest}"
    )
    setprops(vcfuzz1test${fuzztest})
  endforeach()
endif()
