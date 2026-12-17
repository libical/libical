# SPDX-FileCopyrightText: Allen Winter <winter@kde.org>
# SPDX-License-Identifier: LGPL-2.1-only OR MPL-2.0

set(EXECUTABLE_OUTPUT_PATH ${CMAKE_CURRENT_BINARY_DIR})

# Set properties for the test
macro(setprops _name)
  if(UNIX)
    file(MAKE_DIRECTORY "${PROJECT_BINARY_DIR}/bin")
    set_tests_properties(
      ${_name}
      PROPERTIES
        WORKING_DIRECTORY
          "${PROJECT_BINARY_DIR}/bin"
    )
  endif()
  if(WIN32 AND NOT MINGW)
    set(tpath "${PROJECT_BINARY_DIR}/bin;%PATH%")
    if(ICU_FOUND)
      set(tpath "${ICU_BINARY_DIR};${tpath}")
    endif()
    set_tests_properties(
      ${_name}
      PROPERTIES
        ENVIRONMENT
          "PATH=${tpath}"
        WORKING_DIRECTORY
          "${PROJECT_BINARY_DIR}/bin"
    )
  endif()
  if(WIN32 AND MINGW)
    set_tests_properties(
      ${_name}
      PROPERTIES
        WORKING_DIRECTORY
          "${PROJECT_BINARY_DIR}/bin"
    )
  endif()
  if(CYGWIN OR MSYS)
    set_tests_properties(
      ${_name}
      PROPERTIES
        ENVIRONMENT
          "PATH=${EXECUTABLE_OUTPUT_PATH}:${PROJECT_BINARY_DIR}/lib:$ENV{PATH}"
        WORKING_DIRECTORY
          "${PROJECT_BINARY_DIR}/lib"
    )
  endif()
endmacro()

#macro to build (but do not create a test)
macro(buildme _name _srcs)
  set(
    include_directories
    ${PROJECT_BINARY_DIR}
    ${PROJECT_SOURCE_DIR}/src
    ${PROJECT_BINARY_DIR}/src
    ${PROJECT_SOURCE_DIR}/src/libical
    ${PROJECT_BINARY_DIR}/src/libical
    ${PROJECT_SOURCE_DIR}/src/libicalss
    ${PROJECT_BINARY_DIR}/src/libicalss
    ${PROJECT_SOURCE_DIR}/src/libicalvcal
    ${PROJECT_BINARY_DIR}/src/libicalvcal
  )
  if(ICU_FOUND)
    list(APPEND include_directories ${ICU_INCLUDE_DIRS})
  endif()

  if(BDB_FOUND)
    list(APPEND include_directories ${BDB_INCLUDE_DIR})
  endif()

  list(
    APPEND add_definitions
    ${LIBICAL_C_DEFINITIONS}
    ${LIBICAL_TESTING_C_DEFINITIONS}
  )
  add_executable(${_name} ${_srcs})
  add_dependencies(
    ${_name}
    ical
    icalss
    icalvcal
  )

  target_compile_definitions(${_name} PRIVATE ${add_definitions})
  target_include_directories(${_name} PRIVATE ${include_directories})

  target_link_libraries(
    ${_name}
    ical
    icalss
    icalvcal
  )

  if(LIBICAL_CXX_BINDINGS)
    add_dependencies(
      ${_name}
      ical_cxx
      icalss_cxx
    )
    target_link_libraries(
      ${_name}
      ical_cxx
      icalss_cxx
    )
  endif()

  if(DEFINED CMAKE_THREAD_LIBS_INIT)
    target_link_libraries(${_name} ${CMAKE_THREAD_LIBS_INIT})
  endif()
  if(ICU_FOUND)
    target_link_libraries(${_name} ${ICU_LIBRARIES})
  endif()
  if(BDB_FOUND)
    target_link_libraries(${_name} ${BDB_LIBRARY})
  endif()
endmacro()

# Build the test and add the test, making sure the test properties are set
macro(testme _name _srcs)
  buildme(${_name} "${_srcs}")
  add_test(NAME ${_name} COMMAND ${_name})
  setprops(${_name})
endmacro()

########## libical-glib tests #########
if(LIBICAL_GLIB AND LIBICAL_GOBJECT_INTROSPECTION)
  add_subdirectory(libical-glib)
endif()

########## libicalvcard tests #########
add_subdirectory(libicalvcard)

########### next target ###############

set(copycluster_SRCS copycluster.c)
buildme(copycluster "${copycluster_SRCS}")

########### next target ###############

set(
  regression_SRCS
  regression.c
  regression.h
  regression-component.c
  regression-classify.c
  regression-utils.c
  regression-recur.c
  regression-storage.c
  test-malloc.c
  test-malloc.h
)
if(LIBICAL_CXX_BINDINGS)
  list(APPEND regression_SRCS regression-cxx.cpp)
endif()
testme(regression "${regression_SRCS}")
set(test_zoneinfo "${PROJECT_BINARY_DIR}/bin/test-zoneinfo")
file(WRITE "${test_zoneinfo}/zone.tab" "ZZ\t+0000+00000\tEtc/UTC\n")
foreach(zone IN ITEMS UTC GMT+12 Zulu)
  configure_file("${PROJECT_SOURCE_DIR}/test-data/tzif-min" "${test_zoneinfo}/Etc/${zone}" COPYONLY)
endforeach()

########### next target ###############

set(parser_SRCS icaltestparser.c)
buildme(parser "${parser_SRCS}")

file(GLOB TEST_FILES ${PROJECT_SOURCE_DIR}/test-data/*.ics)
foreach(test_file ${TEST_FILES})
  get_filename_component(test_name ${test_file} NAME_WE)
  add_test(
    NAME parser-${test_name}
    COMMAND
      parser ${test_file}
  )
  setprops(parser-${test_name})
endforeach()

########### next target ###############

set(recur_SRCS recur.c)
testme(recur "${recur_SRCS}")

########### next target ###############

if(HAVE_GETOPT) #getopt is required
  set(icalrecur_test_SRCS icalrecur_test.c)
  buildme(icalrecur_test "${icalrecur_test_SRCS}")
endif()

########### next target ###############
if(CMAKE_USE_PTHREADS_INIT)
  set(icaltm_test_SRCS icaltm_test.c)
  testme(icaltm_test "${icaltm_test_SRCS}")
endif()

########### next target ###############

set(testvcal_SRCS testvcal.c)
testme(testvcal "${testvcal_SRCS}")

########### next target ###############

set(process_SRCS process.c)
testme(process "${process_SRCS}")

########### next target ###############

if(NOT USE_BUILTIN_TZDATA AND NOT CYGWIN) #seeing >15% error rate on Cygwin. why?
  set(timezones_SRCS timezones.c)
  testme(timezones "${timezones_SRCS}")
endif()

########### next target ###############

set(builtin_timezones_SRCS builtin_timezones.c)
testme(builtin_timezones "${builtin_timezones_SRCS}")

########### next target ###############
if(NOT CYGWIN AND NOT LIBICAL_ENABLE_MSVC_32BIT_TIME_T)
  configure_file(icalrecur_test.txt icalrecur_test.txt COPYONLY)
  configure_file(icalrecur_test_rscale.txt icalrecur_test_rscale.txt COPYONLY)
  configure_file(icalrecur_test_rscale_withicu.txt icalrecur_test_rscale_withicu.txt COPYONLY)
  configure_file(icalrecur_test_rscale_withicu_dangi.txt icalrecur_test_rscale_withicu_dangi.txt COPYONLY)
  set(icalrecurtest_SRCS icalrecur_test.c)
  buildme(icalrecurtest "${icalrecurtest_SRCS}")

  set(test_cmd "${PROJECT_BINARY_DIR}/src/test/icalrecurtest${CMAKE_EXECUTABLE_SUFFIX}")

  #test non-rscale rrules
  set(reference_data "icalrecur_test.txt")
  set(test_args "-f \"${PROJECT_BINARY_DIR}/src/test/${reference_data}\"")
  add_test(
    NAME icalrecurtest
    COMMAND
      ${CMAKE_COMMAND} -D test_cmd=${test_cmd} -D test_args:string=${test_args} -P
      ${PROJECT_SOURCE_DIR}/cmake/run_test.cmake
  )
  setprops(icalrecurtest)

  #test rscale rrules without ICU
  set(reference_data "icalrecur_test_rscale.txt")
  set(test_args "-f \"${PROJECT_BINARY_DIR}/src/test/${reference_data}\"")
  add_test(
    NAME icalrecurtest-rscale
    COMMAND
      ${CMAKE_COMMAND} -D test_cmd=${test_cmd} -D test_args:string=${test_args} -P
      ${PROJECT_SOURCE_DIR}/cmake/run_test.cmake
  )
  setprops(icalrecurtest-rscale)

  if(ICU_FOUND)
    #test rscale rrules with ICU
    set(reference_data "icalrecur_test_rscale_withicu.txt")
    set(test_args "-f \"${PROJECT_BINARY_DIR}/src/test/${reference_data}\"")
    add_test(
      NAME icalrecurtest-rscale-withicu
      COMMAND
        ${CMAKE_COMMAND} -D test_cmd=${test_cmd} -D test_args:string=${test_args} -P
        ${PROJECT_SOURCE_DIR}/cmake/run_test.cmake
    )
    setprops(icalrecurtest-rscale-withicu)

    if(HAVE_ICU_DANGI)
      #test rscale rrules with ICU and DANGI
      set(reference_data "icalrecur_test_rscale_withicu_dangi.txt")
      set(test_args "-f \"${PROJECT_BINARY_DIR}/src/test/${reference_data}\"")
      add_test(
        NAME icalrecurtest-rscale-withicu-dangi
        COMMAND
          ${CMAKE_COMMAND} -D test_cmd=${test_cmd} -D test_args:string=${test_args} -P
          ${PROJECT_SOURCE_DIR}/cmake/run_test.cmake
      )
      setprops(icalrecurtest-rscale-withicu-dangi)
    endif()
  endif()
endif()

########### next target ###############

set(icalparser_ctrl_test_SRCS icalparser_ctrl_test.c)
testme(parser_ctrl "${icalparser_ctrl_test_SRCS}")

########### next target ###############

if(LIBICAL_CXX_BINDINGS)
  testme(vcf_leak vcf_leak.cpp)
endif()

########### next target ###############

set(fuzz_sources)
if(LIBICAL_DEVMODE_MEMORY_CONSISTENCY)
  set(
    fuzz_sources
    regression.h
    regression-utils.c
    test-malloc.c
  )
endif()

set(
  fuzz1_SRCS
  icalcomponent_fuzz1.c
  ${fuzz_sources}
)
buildme(icalcomponent_fuzz1 "${fuzz1_SRCS}")
set(
  fuzz2_SRCS
  icalcomponent_fuzz2.c
  ${fuzz_sources}
)
buildme(icalcomponent_fuzz2 "${fuzz2_SRCS}")

testme(icaltime_fuzz icaltime_fuzz.c)
testme(icalcomponent_timefuzz icalcomponent_timefuzz.c)
testme(icaltimezone_fuzz icaltimezone_fuzz.c)

if(LIBICAL_BUILD_TESTING_BIGFUZZ)
  list(
    APPEND FUZZ_FILES
    52787 # cpu timeout fails beyond 60s
    56171
    56539 # memory usage exceeds 2560mb
    69341
    69344
    69527
    42517512 # UBSAN cpu timeout exceeds 60s
    42521679 # out-of-memory
    42536507 # cpu timeout fails beyond 60s
    42536390
    448424495
    448717854
    458943970 # Heap-buffer-overflow WRITE 1
    460946139 # cpu timeout fails beyond 60s
    462342205 # ASAN cpu timeout exceeds 60s
    463617307 # ASAN cpu timeout exceeds 60s
    464655084 # ASAN cpu timeout exceeds 60s
    466309165 # ASAN cpu timeout exceeds 60s
    472865252 # UBSAN cpu timeout exceeds 60s
    476187660 # ASAN cpu timeout exceeds 60s
    492956874 # UBSAN cpu timeout exceeds 60s
    549393074 # out of memory
    560953111 # out of memory
    563849777 # integer-overflow icaltimezone_adjust_change
    565490012 # integer-overflow icaltimezone_expand_timezone
    565927836 # out of memory
    581365607 # LSAN direct-leak
    585355251 # ASAN direct-leak
    ubsan
    ubsan2
    ubsan3
    ubsan4 # integer overflow in icalpvl_newlist
    ubsan5 # integer overflow in icalpvl_new_element
  )
  # any test that runs longer than 1 minute (approx)
  if(LIBICAL_BUILD_TESTING_LONGRUNNING)
    list(
      APPEND FUZZ_FILES
      69888 # cpu timeout fails beyond 60s
      479865113 # ASAN cpu timeout exceeds 60s
    )
  endif()

  foreach(fuzztest ${FUZZ_FILES})
    add_test(
      NAME fuzz1test${fuzztest}
      COMMAND
        icalcomponent_fuzz1 "${PROJECT_SOURCE_DIR}/test-data/fuzz${fuzztest}"
    )
    setprops(fuzz1test${fuzztest})

    add_test(
      NAME fuzz2test${fuzztest}
      COMMAND
        icalcomponent_fuzz2 "${PROJECT_SOURCE_DIR}/test-data/fuzz${fuzztest}"
    )
    setprops(fuzz2test${fuzztest})
  endforeach()
endif()

########### next target ###############

buildme(icalmerge_fuzz1 icalmerge_fuzz1.c)
if(LIBICAL_BUILD_TESTING_BIGFUZZ)
  foreach(mergetest merge1 merge3 merge4)
    add_test(
      NAME mergetest${mergetest}
      COMMAND
        icalmerge_fuzz1 "${PROJECT_SOURCE_DIR}/test-data/fuzz${mergetest}"
    )
    setprops(mergetest${mergetest})
  endforeach()
endif()
