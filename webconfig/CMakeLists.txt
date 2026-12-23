# ~~~
# Summary:      Touch friendly configuration page for plugins on Android
# License:      GPLv3+
# Copyright (c) 2026 Pavel Kalian
#
# Exports:
#   ocpn::webconfig
#
# Uses the wxWidgets (and on Android Qt) setup of the plugin. Works on Android
# and, for tests and development of forms, on Linux.
# ~~~

cmake_minimum_required(VERSION 3.10)

if (TARGET ocpn::webconfig)
  return ()
endif ()

find_package(Threads REQUIRED)

# Embed the page so that plugins do not have to install it
set_property(
  DIRECTORY
  APPEND
  PROPERTY CMAKE_CONFIGURE_DEPENDS webconfig.html
)
file(READ webconfig.html WEBCONFIG_PAGE)
configure_file(page.cpp.in ${CMAKE_CURRENT_BINARY_DIR}/page.cpp @ONLY)

add_library(
  WEBCONFIG STATIC webconfig.cpp webconfig.h
                   ${CMAKE_CURRENT_BINARY_DIR}/page.cpp
)
add_library(ocpn::webconfig ALIAS WEBCONFIG)

# OpenCPN loads plugins with global symbols. Hide ours, plugins with different
# versions of this library must not share them.
set_target_properties(
  WEBCONFIG
  PROPERTIES POSITION_INDEPENDENT_CODE ON
             CXX_VISIBILITY_PRESET hidden
             VISIBILITY_INLINES_HIDDEN ON
             CXX_STANDARD 17
             CXX_STANDARD_REQUIRED ON
)
target_include_directories(WEBCONFIG PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(WEBCONFIG PUBLIC Threads::Threads)
