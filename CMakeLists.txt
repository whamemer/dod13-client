#
# Copyright (c) 2016 Alibek Omarov
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in all
# copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.
#

# 3.9 added captures in if(MATCHES), 3.10 is the oldest version CMake no longer warns about
cmake_minimum_required(VERSION 3.10)

if(NOT ${CMAKE_VERSION} VERSION_LESS "3.15.0")
	cmake_policy(SET CMP0091 NEW)
	# use the static CRT for all targets
	set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# the C sources (game_shared/vcs_info.c, public/safe_snprintf.c) are written in C99
set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED ON)

# MiniUTL needs static_assert
set(CMAKE_CXX_STANDARD 11)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Install custom module path
set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} "${CMAKE_CURRENT_SOURCE_DIR}/cmake/")

include(CheckIncludeFile)
include(CheckFunctionExists)
include(CheckCSourceCompiles)
include(VSForceXPToolchain) # Force XP toolchain for Visual Studio
include(CheckIPOSupported)

project (DOD13-CLIENT)

#--------------
# USER DEFINES \
################\
option(BUILD_CLIENT "Build client dll" ON)
option(BUILD_MAINUI "Build the main menu library (menu), it is loaded instead of the menu of the engine" ON)
option(BUILD_SERVER "Build the server library (dod) from the submodule 3rdparty/ReGameDLL_DOD" ON)
option(LTO "Enable interprocedural optimization" OFF)
option(POLLY "Enable pollyhedral optimization" OFF)
option(ANDROID_APK "Enable APK styled deploy" OFF)

# the bots (YaPB for Day of Defeat, 3rdparty/yapb) are a server library that loads the library of the game: the engine starts them with
# -dll. They need C++20 and CMake 3.22; on Android the APK has no way to give the engine -dll yet
if(${CMAKE_SYSTEM_NAME} STREQUAL "Android")
	option(BUILD_BOTS "Build the bots (YaPB), they are installed into dlls of the game directory" OFF)
else()
	option(BUILD_BOTS "Build the bots (YaPB), they are installed into dlls of the game directory" ON)
endif()

if(CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
	set(CMAKE_INSTALL_PREFIX "")
endif()

if(CMAKE_SIZEOF_VOID_P EQUAL 4 OR
	((WIN32 OR ${CMAKE_SYSTEM_NAME} STREQUAL "Linux")
	AND (CMAKE_SYSTEM_PROCESSOR STREQUAL "x64"
	OR CMAKE_SYSTEM_PROCESSOR STREQUAL "X64"
	OR CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64"
	OR CMAKE_SYSTEM_PROCESSOR STREQUAL "X86_64"
	OR CMAKE_SYSTEM_PROCESSOR STREQUAL "amd64"
	OR CMAKE_SYSTEM_PROCESSOR STREQUAL "AMD64"
	OR CMAKE_SYSTEM_PROCESSOR STREQUAL "EM64T")))
	option(64BIT "Disable auto -m32 appending to compiler flags" OFF)
else()
	option(64BIT "Disable auto -m32 appending to compiler flags" ON)
endif()

# It seems CMAKE_SYSTEM_PROCESSOR parameter completely useless for APPLE platform,
# so may need to set options here manually.
if((WIN32 OR ${CMAKE_SYSTEM_NAME} STREQUAL "Linux")
	AND (((CMAKE_SYSTEM_PROCESSOR STREQUAL "x64"
	OR CMAKE_SYSTEM_PROCESSOR STREQUAL "X64"
	OR CMAKE_SYSTEM_PROCESSOR STREQUAL "x86_64"
	OR CMAKE_SYSTEM_PROCESSOR STREQUAL "X86_64"
	OR CMAKE_SYSTEM_PROCESSOR STREQUAL "amd64"
	OR CMAKE_SYSTEM_PROCESSOR STREQUAL "AMD64"
	OR CMAKE_SYSTEM_PROCESSOR STREQUAL "EM64T") AND NOT 64BIT)
	OR CMAKE_SYSTEM_PROCESSOR STREQUAL "x86"
	OR CMAKE_SYSTEM_PROCESSOR STREQUAL "X86"
	OR CMAKE_SYSTEM_PROCESSOR STREQUAL "i386"
	OR CMAKE_SYSTEM_PROCESSOR STREQUAL "i486"
	OR CMAKE_SYSTEM_PROCESSOR STREQUAL "i586"
	OR CMAKE_SYSTEM_PROCESSOR STREQUAL "i686"))
	option(GOLDSOURCE_SUPPORT "Build goldsource compatible client library" ON)
	set(USE_STATIC_FREEVGUI OFF)
else()
	option(GOLDSOURCE_SUPPORT "Build goldsource compatible client library" OFF)
	# no prebuilt vgui shared library exists here by default, so link FreeVGUI into the client
	set(USE_STATIC_FREEVGUI ON)
endif()

#-----------------
# MAIN BUILD CODE \
###################\

CHECK_FUNCTION_EXISTS(strlcpy HAVE_STRLCPY)
CHECK_FUNCTION_EXISTS(strlcat HAVE_STRLCAT)

file(STRINGS "mod_options.txt" MOD_OPTIONS_STRINGS REGEX "^([A-Za-z0-9_-]+)=([A-Za-z0-9_-]+)\ \#\ (.*)$")
foreach(LINE IN LISTS MOD_OPTIONS_STRINGS)
	# file() itself doesn't populate CMAKE_MATCH_<n>, so
	# reparse the string

	if(${LINE} MATCHES "^([A-Za-z0-9_-]+)=([A-Za-z0-9_-]+)\ \#\ (.*)$")
		# detect boolean options
		if(${CMAKE_MATCH_2} STREQUAL "ON" OR ${CMAKE_MATCH_2} STREQUAL "OFF")
			option(${CMAKE_MATCH_1} "${CMAKE_MATCH_3}" ${CMAKE_MATCH_2})

			# let's check it here as well
			if(${CMAKE_MATCH_1})
				message(STATUS ${CMAKE_MATCH_3} " is enabled")
				add_definitions(-D${CMAKE_MATCH_1})
			else()
				message(STATUS ${CMAKE_MATCH_3} " is disabled")
			endif()
		else()
			message(STATUS ${CMAKE_MATCH_3} " set to " ${CMAKE_MATCH_2})
			set(${CMAKE_MATCH_1} "${CMAKE_MATCH_2}" CACHE STRING "${CMAKE_MATCH_3}")
		endif()
	endif()
endforeach()

if(ANDROID_APK)
	set(GAMEDIR ".")
	set(CLIENT_INSTALL_DIR ".")
endif()


if(CMAKE_SIZEOF_VOID_P EQUAL 8 AND NOT 64BIT)
	if(MSVC)
		message(FATAL_ERROR "Add \"-D64BIT=ON\" to build 64-bit version of SDK or add \"-A Win32\" if you want to build a 32-bit version")
	else()
		set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -m32")
		set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -m32")
		set(CMAKE_EXE_LINKER_FLAGS "${CMAKE_EXE_LINKER_FLAGS} -m32")
	endif()
	set(CMAKE_SIZEOF_VOID_P 4)
endif()

if(64BIT AND CMAKE_SIZEOF_VOID_P EQUAL 4)
	message(FATAL_ERROR "You enabled XASH_64BIT, but compiler can't create 64 bit code!")
endif()

if(${CMAKE_SYSTEM_NAME} STREQUAL "Android")
	find_program(TERMUX_INFO termux-info)
	if(NOT TERMUX_INFO)
		# no-op
	else()
		# set through flags because otherwise macro won't be seen in tests
		set(CMAKE_C_FLAGS "${CMAKE_C_FLAGS} -D__TERMUX__=1")
		set(CMAKE_CXX_FLAGS "${CMAKE_C_FLAGS} -D__TERMUX__=1")
	endif()
endif()

# Xash3D FWGS Library Naming Scheme compliance
# see documentation: https://github.com/FWGS/xash3d-fwgs/blob/master/Documentation/extensions/library-naming.md
include(LibraryNaming)

if(CMAKE_SIZEOF_VOID_P EQUAL 8)
	message(STATUS "Building for 64 Bit")
else()
	message(STATUS "Building for 32 Bit")
endif()

if (MINGW)
	set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -static-libstdc++ -static-libgcc")
	set(CMAKE_SHARED_LINKER_FLAGS "${CMAKE_SHARED_LINKER_FLAGS} -Wl,--add-stdcall-alias")
endif()

if(NOT MSVC)
	#add_compile_options(-Wempty-body) # GCC/Clang flag
	add_compile_options(-Wreturn-type) # GCC/Clang flag
else()
	add_definitions(-D_CRT_SILENCE_NONCONFORMING_TGMATH_H)
endif()

if(VITA)
	add_compile_options(-fno-use-cxa-atexit)
endif()

if(LTO)
	check_ipo_supported(RESULT HAVE_LTO OUTPUT LTO_ERROR)
	if(HAVE_LTO)
		message(STATUS "IPO / LTO enabled")
	else()
		message(STATUS "IPO / LTO not supported: ${LTO_ERROR}")
	endif()
endif()

check_include_file("tgmath.h" HAVE_TGMATH_H)
if(HAVE_TGMATH_H)
	if(NOT MSVC)
		set(CMAKE_REQUIRED_LIBRARIES "m")
	endif()
	check_c_source_compiles("#include <tgmath.h>
	const float val = 2, val2 = 3;
	int main(){ return (int)(-asin(val) + cos(val2)); }" HAVE_VALID_TGMATH_H )
	if(${HAVE_VALID_TGMATH_H})
		add_definitions(-DHAVE_TGMATH_H)
	endif()
endif()

# cl_dll.h includes <cmath> first when it is usable, before cl_util.h defines the fabs macro (waf does the same)
include(CheckCXXSourceCompiles)
check_cxx_source_compiles("#include <cmath>
	int main(){ return (int)sqrt(2.0f); }" HAVE_CMATH)
if(HAVE_CMATH)
	add_definitions(-DHAVE_CMATH)
endif()

add_subdirectory(game_shared)

if(BUILD_CLIENT)
	message(STATUS "Building client enabled")

	add_subdirectory(freevgui)
	add_subdirectory(cl_dll)
endif()

if(BUILD_MAINUI)
	message(STATUS "Building main menu enabled")

	# the fonts of the menu are drawn with stb_truetype outside of Windows (GDI there), so FreeType is not needed
	if(NOT WIN32)
		set(MAINUI_USE_STB ON CACHE BOOL "Use stb_truetype.h for rendering(*nix-only)" FORCE)
	endif()

	if(WIN32)
		# the install rule of mainui_cpp copies the import library menu.lib to cl_dlls too, the menu is installed here
		# without it: the subdirectory is out of "all" and of the install, the target itself is built with "all"
		add_subdirectory(3rdparty/mainui_cpp EXCLUDE_FROM_ALL)
		set_target_properties(menu PROPERTIES EXCLUDE_FROM_ALL OFF)
		install(TARGETS menu RUNTIME DESTINATION "${GAMEDIR}/${CLIENT_INSTALL_DIR}")
	else()
		add_subdirectory(3rdparty/mainui_cpp)
	endif()
endif()

# The server is a project of its own (hlsdk-portable too): its mod_options.txt and its cmake modules, the library goes to
# dod/dlls. Its LibraryNaming.cmake is a copy of ours, so include_guard does not skip it, and its checks skip a group that
# was found here already: the groups are unset in the scope of the function, the client keeps them.
function(add_server_project)
	unset(XASH_PLATFORM)
	unset(XASH_ARCHITECTURE)
	unset(XASH_ENDIANNESS)
	add_subdirectory(3rdparty/ReGameDLL_DOD)
endfunction()

if(BUILD_SERVER)
	message(STATUS "Building server enabled")
	add_server_project()
endif()

# The bots (YaPB) are a project of their own too: the names that put the library to dod/dlls, next to the library of the game it
# loads, stay in the scope of the function
function(add_bots_project)
	set(GAME_DIR "${GAMEDIR}")
	set(SERVER_INSTALL_DIR "dlls")
	set(YAPB_64BIT ${64BIT} CACHE BOOL "Build as 64-bit binary" FORCE)
	set(YAPB_WITH_AMXX OFF CACHE BOOL "Build AMX Mod X module (i386 only)" FORCE)

	# YaPB takes its flags and the suffix of its name from the processor; on a Mac that builds for another one
	# (CMAKE_OSX_ARCHITECTURES) it is the processor of the target
	list(LENGTH CMAKE_OSX_ARCHITECTURES OSX_ARCH_COUNT)
	if(APPLE AND OSX_ARCH_COUNT EQUAL 1)
		set(CMAKE_SYSTEM_PROCESSOR "${CMAKE_OSX_ARCHITECTURES}")
	endif()

	add_subdirectory(3rdparty/yapb)
endfunction()

if(BUILD_BOTS)
	message(STATUS "Building the bots enabled")
	add_bots_project()
endif()

if(NOT BUILD_CLIENT AND NOT BUILD_MAINUI AND NOT BUILD_SERVER AND NOT BUILD_BOTS)
	message(FATAL_ERROR "Nothing to build")
endif()

if(POLLY)
	if(CMAKE_CXX_COMPILER_ID STREQUAL "Clang")
		add_compile_options(-mllvm -polly)
	elseif(CMAKE_CXX_COMPILER_ID STREQUAL "GNU")
		add_compile_options(-fgraphite-identity -floop-interchange -floop-block)
	endif()
endif()

# The extras of the game: the pictures of the menu (gfx/shell), the touch controls, userconfig.d. They are packed into extras.pk3
# that is installed into the game directory next to the client library. On Android they are packed into the APK by gradle
# (assets of android/app/build.gradle), the engine reads them from there.
set(EXTRAS_DIR "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/dod13client-extras")

# the configs of the bots (addons/yapb/conf) come from the submodule into the same archive; their graphs and the annotations of the maps
# are in the extras. They are packed when the submodule is there, built or not: the bots of Linux are built out of the steam runtime
set(EXTRAS_SOURCES "")

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/yapb/cfg")
	list(APPEND EXTRAS_SOURCES "${CMAKE_CURRENT_SOURCE_DIR}/3rdparty/yapb/cfg")
endif()
list(APPEND EXTRAS_SOURCES "${EXTRAS_DIR}")

if(EXISTS "${EXTRAS_DIR}" AND NOT ${CMAKE_SYSTEM_NAME} STREQUAL "Android")
	# the build looks for new files of the extras by itself when CMake can do it
	if(NOT ${CMAKE_VERSION} VERSION_LESS "3.12.0")
		set(EXTRAS_GLOB_ARGS CONFIGURE_DEPENDS)
	endif()

	set(EXTRAS_FILES "")
	set(EXTRAS_PATHS "")

	foreach(SOURCE IN LISTS EXTRAS_SOURCES)
		# of the configs of the submodule only the ones of the bots, its scripts of AMX Mod X have no use in the game
		if(SOURCE STREQUAL EXTRAS_DIR)
			set(SOURCE_GLOB "${SOURCE}/*")
		else()
			set(SOURCE_GLOB "${SOURCE}/addons/yapb/*")
		endif()

		file(GLOB_RECURSE SOURCE_FILES RELATIVE "${SOURCE}" ${EXTRAS_GLOB_ARGS} "${SOURCE_GLOB}")
		file(GLOB_RECURSE SOURCE_PATHS ${EXTRAS_GLOB_ARGS} "${SOURCE_GLOB}")
		list(APPEND EXTRAS_FILES ${SOURCE_FILES})
		list(APPEND EXTRAS_PATHS ${SOURCE_PATHS})
	endforeach()

	# a file of the extras with the path of a file of the configs takes its place (the extras are copied after the configs)
	list(REMOVE_DUPLICATES EXTRAS_FILES)

	if(EXTRAS_FILES)
		set(EXTRAS_OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/extras.pk3")
		set(EXTRAS_LIST "${CMAKE_CURRENT_BINARY_DIR}/extras.txt")
		set(EXTRAS_STAGE "${CMAKE_CURRENT_BINARY_DIR}/extras")

		# one file per line, no directories: the engine does not need their entries in the archive
		string(REPLACE ";" "\n" EXTRAS_LIST_TEXT "${EXTRAS_FILES}")
		file(WRITE "${EXTRAS_LIST}" "${EXTRAS_LIST_TEXT}\n")

		# the sources are put together in one directory of the build, the archive is made from there
		set(EXTRAS_STAGE_COMMANDS COMMAND ${CMAKE_COMMAND} -E remove_directory "${EXTRAS_STAGE}")

		foreach(SOURCE IN LISTS EXTRAS_SOURCES)
			list(APPEND EXTRAS_STAGE_COMMANDS COMMAND ${CMAKE_COMMAND} -E copy_directory "${SOURCE}" "${EXTRAS_STAGE}")
		endforeach()

		add_custom_command(
			OUTPUT "${EXTRAS_OUTPUT}"
			${EXTRAS_STAGE_COMMANDS}
			COMMAND ${CMAKE_COMMAND} -E chdir "${EXTRAS_STAGE}" ${CMAKE_COMMAND} -E tar cf "${EXTRAS_OUTPUT}" --format=zip "--files-from=${EXTRAS_LIST}"
			WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
			DEPENDS ${EXTRAS_PATHS} "${EXTRAS_LIST}"
			COMMENT "Packing extras.pk3"
			VERBATIM
		)

		add_custom_target(generate_extras ALL DEPENDS "${EXTRAS_OUTPUT}")

		install(FILES "${EXTRAS_OUTPUT}" DESTINATION "${GAMEDIR}")
	endif()
else()
	message(STATUS "No extras (3rdparty/dod13client-extras), the game directory gets no extras.pk3")
endif()
