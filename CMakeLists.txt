# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.9)
project(PtolemyDock C)
# A Carbon application: only CarbonLib's utility windows float above other applications on Mac OS 9.
if(NOT CMAKE_SYSTEM_NAME STREQUAL "RetroCarbon")
    message(FATAL_ERROR "Configure with Retro68's retrocarbon.toolchain.cmake")
endif()
add_application(PtolemyDock dock.c dock.r CREATOR PtDk)
target_compile_options(PtolemyDock PRIVATE -std=gnu99 -Os -Wall -Wextra -Werror -mcpu=750 -ffunction-sections)
