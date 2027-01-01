cmake_minimum_required(VERSION 3.20)
project(rscopied VERSION 3.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

find_package(Threads REQUIRED)

add_library(rscopied_core STATIC
  src/accept.cpp src/carry.cpp src/data.cpp src/diff.cpp src/folders.cpp src/learn.cpp src/match.cpp src/merge.cpp src/report.cpp src/units.cpp)
target_include_directories(rscopied_core PUBLIC src)
target_link_libraries(rscopied_core PUBLIC Threads::Threads)
if(MSVC)
  target_compile_options(rscopied_core PUBLIC /W4 /utf-8 /permissive-)
else()
  target_compile_options(rscopied_core PUBLIC -Wall -Wextra)
endif()

add_executable(rscopied src/main.cpp)
target_link_libraries(rscopied PRIVATE rscopied_core)
target_compile_definitions(rscopied PRIVATE RSCOPIED_VERSION="${PROJECT_VERSION}")

add_executable(rscopied-build src/build.cpp)
target_link_libraries(rscopied-build PRIVATE rscopied_core)
if(MSVC)
  target_sources(rscopied PRIVATE src/utf8.manifest)
  target_sources(rscopied-build PRIVATE src/utf8.manifest)
endif()

include(CTest)
if(BUILD_TESTING AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/test.cpp)
  add_executable(rscopied-test tests/test.cpp)
  target_link_libraries(rscopied-test PRIVATE rscopied_core)
  if(MSVC)
    target_sources(rscopied-test PRIVATE src/utf8.manifest)
  endif()
  add_test(NAME rscopied-test
    COMMAND rscopied-test $<TARGET_FILE:rscopied> $<TARGET_FILE:rscopied-build>
            ${CMAKE_CURRENT_SOURCE_DIR}/data/libraries.txt)
endif()

install(TARGETS rscopied RUNTIME DESTINATION bin)
# The program looks for it next to itself.
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/rscopied.dat DESTINATION bin OPTIONAL)
