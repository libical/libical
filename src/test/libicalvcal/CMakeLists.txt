# SPDX-FileCopyrightText: Allen Winter <winter@kde.org>
# SPDX-License-Identifier: LGPL-2.1-only OR MPL-2.0

include(CTest)

#macro to build (but do not create a test)
macro(vcalbuildme _name _srcs)
  set(
    include_directories
    ${PROJECT_BINARY_DIR}
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_BINARY_DIR}/src
    ${PROJECT_SOURCE_DIR}/src/libical
    ${PROJECT_BINARY_DIR}/src/libical
    ${PROJECT_SOURCE_DIR}/src/libicalvcal
    ${PROJECT_BINARY_DIR}/src/libicalvcal
  )
  list(
    APPEND add_definitions
    ${LIBICAL_C_DEFINITIONS}
    ${LIBICAL_TESTING_C_DEFINITIONS}
  )
  add_executable(${_name} ${_srcs})
  add_dependencies(${_name} icalvcal)
  target_compile_definitions(${_name} PRIVATE ${add_definitions})
  target_include_directories(${_name} PRIVATE ${include_directories})
  target_link_libraries(${_name} icalvcal)
endmacro()

# Build the test and add the test, making sure the test properties are set
macro(vcaltestme _name _srcs)
  vcalbuildme(${_name} "${_srcs}")
  add_test(NAME ${_name} COMMAND ${_name})
  setprops(${_name})
endmacro()

vcaltestme(testvcal testvcal.c)
vcaltestme(vcal_parse_twice_leak vcal_parse_twice_leak.c)
if(LIBICAL_CXX_BINDINGS)
  testme(vcal_parse_leaktest vcal_parse_leaktest.cpp)
  testme(vcal_reentranttest vcal_reentranttest.cpp)
endif()
