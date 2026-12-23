# ~~~
# Summary:      Touch friendly pages for plugins on Android
# License:      GPLv3+
# Copyright (c) 2026 Pavel Kalian
#
# Exports:
#   ocpn::webui
#
# Uses the wxWidgets (and on Android Qt) setup of the plugin. Works on Android
# and, for tests and development of forms, on Linux.
# ~~~

cmake_minimum_required(VERSION 3.10)

if (TARGET ocpn::webui)
  return ()
endif ()

find_package(Threads REQUIRED)

# Embed the page so that plugins do not have to install it
set_property(
  DIRECTORY
  APPEND
  PROPERTY CMAKE_CONFIGURE_DEPENDS webui.html
)
file(READ webui.html WEBUI_PAGE)
configure_file(page.cpp.in ${CMAKE_CURRENT_BINARY_DIR}/page.cpp @ONLY)

add_library(
  WEBUI STATIC webui.cpp webui.h
                   ${CMAKE_CURRENT_BINARY_DIR}/page.cpp
)
add_library(ocpn::webui ALIAS WEBUI)

# OpenCPN loads plugins with global symbols. Hide ours, plugins with different
# versions of this library must not share them.
set_target_properties(
  WEBUI
  PROPERTIES POSITION_INDEPENDENT_CODE ON
             CXX_VISIBILITY_PRESET hidden
             VISIBILITY_INLINES_HIDDEN ON
             CXX_STANDARD 17
             CXX_STANDARD_REQUIRED ON
)
target_include_directories(WEBUI PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(WEBUI PUBLIC Threads::Threads)
