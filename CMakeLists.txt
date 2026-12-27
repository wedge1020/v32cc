# ----------------------------------------------------------------------------
#   CMake build for v32cc, the C compiler (and C library) for the Vircon32 console
#
#   Laid out after the CMake builds of v32lua, v32opt and v32c++ (v32lua is the
#   reference). This is an ALTERNATIVE to the base Makefile, which keeps working
#   exactly as before (`make`, `make check`, `make sysinstall`, ...); the two
#   never share build products. Build out of tree, and NOT in ./build: the
#   Makefile keeps its objects there and its `make clean` removes the directory.
#
#       cmake -S . -B build-cmake   (MSYS2/MinGW: add -G "MSYS Makefiles")
#       cmake --build build-cmake
#       ctest --test-dir build-cmake
#       cmake --install build-cmake        (may need sudo / an elevated shell)
#       cmake --build build-cmake --target uninstall
#       cpack --config build-cmake/CPackConfig.cmake
#
#   What is built: the compiler (bin/v32cc) and then, with that compiler, the
#   library archives (bin/lib/*.v32a: the C library, its --long-long=64 build,
#   libv32ll and libv32tlsf), exactly as `make` does. With
#   -DV32CC_BUILD_STAGES=ON also the stages as separate programs (v32cpp,
#   v32cc1, v32ld) and the staged driver (v32cc-driver); those are only for the
#   stage tests and are not installed (docs/STAGES.md).
#
#   Default install locations (as for `make sysinstall`; the community tools
#   share v32tools/, next to the DevTools):
#
#       Linux / macOS: /usr/local/bin/v32cc
#                      /usr/local/Vircon32/v32tools/include/v32cc/...  (headers)
#                      /usr/local/Vircon32/v32tools/library/v32cc/*.v32a
#                      /usr/local/share/doc/v32cc/   /usr/local/share/man/man{1,3}
#       Windows      : <Program Files>/Vircon32/v32tools/v32cc.exe
#                      <Program Files>/Vircon32/v32tools/include/v32cc/...
#                      <Program Files>/Vircon32/v32tools/library/v32cc/*.v32a
#                      <Program Files>/Vircon32/v32tools/docs/v32cc/  (documents, manual pages)
#
#   Change the root with -DCMAKE_INSTALL_PREFIX=<dir> when configuring (or
#   `cmake --install ... --prefix <dir>`; DESTDIR works). The header and library
#   directories are compiled into v32cc (V32CC_INCDIR, V32CC_LIBDIR) as fallbacks
#   after the locations next to the program; v32cc looks beside itself first
#   (inc, ../inc, lib, ../lib, ../Vircon32/v32tools/..., include/v32cc,
#   library/v32cc), so a relocated tree keeps working.
#
#   Needs only a C99 compiler; Python 3 for the tests. (Unlike v32as there is
#   no flex or bison: the lexer and parser are hand-written.)
# ----------------------------------------------------------------------------

cmake_minimum_required(VERSION 3.13...3.31)

# Refuse an in-source build: CMake's generated Makefile would overwrite the
# project's own hand-written base Makefile.
#
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_BINARY_DIR)
    message(FATAL_ERROR
        "v32cc: in-source CMake builds are not supported -- they would "
        "overwrite the base Makefile. Build in a separate directory:\n"
        "    cmake -S . -B build-cmake\n"
        "First remove the CMakeCache.txt and CMakeFiles/ just created here.")
endif()

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING
        "Choose the type of build (Debug, Release, RelWithDebInfo, MinSizeRel)" FORCE)
endif()

# ----------------------------------------------------------------------------
#   VERSION (single source: inc/v32cc.h)
# ----------------------------------------------------------------------------

file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/inc/v32cc.h" V32CC_VERSION_LINE
     REGEX "^#define[ \t]+V32CC_VERSION[ \t]+\"[^\"]*\"")
string(REGEX REPLACE "^#define[ \t]+V32CC_VERSION[ \t]+\"([^\"]*)\".*" "\\1"
       V32CC_VERSION "${V32CC_VERSION_LINE}")
if(NOT V32CC_VERSION)
    message(FATAL_ERROR "v32cc: could not read V32CC_VERSION from inc/v32cc.h")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${CMAKE_CURRENT_SOURCE_DIR}/inc/v32cc.h")

if(V32CC_VERSION MATCHES "^([0-9][0-9][0-9][0-9])([0-9][0-9])([0-9][0-9])")
    set(V32CC_NUMERIC_VERSION "${CMAKE_MATCH_1}.${CMAKE_MATCH_2}.${CMAKE_MATCH_3}")
else()
    set(V32CC_NUMERIC_VERSION "0.0.0")
endif()

project(v32cc
        VERSION ${V32CC_NUMERIC_VERSION}
        DESCRIPTION "C compiler and C library for the Vircon32 fantasy console"
        HOMEPAGE_URL "https://github.com/wedge1020/v32cc"
        LANGUAGES C)

# ----------------------------------------------------------------------------
#   IDENTIFY HOST ENVIRONMENT
# ----------------------------------------------------------------------------

if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(TARGET_BITS "64")
elseif(CMAKE_SIZEOF_VOID_P EQUAL 4)
    set(TARGET_BITS "32")
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Windows")
    set(TARGET_OS "windows")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Darwin")
    set(TARGET_OS "mac")
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set(TARGET_OS "linux")
else()
    set(TARGET_OS "${CMAKE_SYSTEM_NAME}")
endif()

# v32cc is portable C99 plus <unistd.h> (the staged driver also needs fork and
# pipe, so it is not built on Windows). The Vircon32 DevTools, and the other
# community tools, are built with MSYS2 + MinGW on Windows; so is this.
#
include(CheckIncludeFile)
check_include_file(unistd.h V32CC_HAVE_UNISTD_H)
if(MSVC OR NOT V32CC_HAVE_UNISTD_H)
    message(FATAL_ERROR
        "v32cc: needs a GCC- or Clang-style toolchain with <unistd.h>. On "
        "Windows, build with MSYS2 + MinGW-w64, e.g. from a UCRT64 shell:\n"
        "    cmake -S . -B build-cmake -G \"MSYS Makefiles\"")
endif()

# ----------------------------------------------------------------------------
#   INSTALL LOCATIONS
# ----------------------------------------------------------------------------

# On Windows, CMake's default prefix would be "<Program Files>/v32cc". Install
# under "<Program Files>/Vircon32" instead -- the DevTools' own root -- with
# v32cc.exe in v32tools/, beside v32opt.exe, v32lua.exe and v32c++.exe, so one
# PATH entry covers the community tools. An explicit -DCMAKE_INSTALL_PREFIX
# always wins.
#
if(TARGET_OS STREQUAL "windows" AND CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    get_filename_component(V32CC_PREFIX_NAME   "${CMAKE_INSTALL_PREFIX}" NAME)
    get_filename_component(V32CC_PROGRAM_FILES "${CMAKE_INSTALL_PREFIX}" DIRECTORY)
    if(V32CC_PREFIX_NAME STREQUAL PROJECT_NAME)
        set(CMAKE_INSTALL_PREFIX "${V32CC_PROGRAM_FILES}/Vircon32" CACHE PATH
            "Install path prefix, prepended onto install directories." FORCE)
    endif()
endif()

include(GNUInstallDirs)   # bin, share/man (CMAKE_INSTALL_PREFIX defaults to /usr/local on Unix)

if(TARGET_OS STREQUAL "windows")
    set(V32CC_TOOLS_ROOT        "v32tools")
    set(V32CC_DEFAULT_BINDIR    "v32tools")
    set(V32CC_DEFAULT_MANROOT   "v32tools/docs/v32cc/man")
    set(V32CC_DEFAULT_DOCDIR    "v32tools/docs/v32cc")
else()
    set(V32CC_TOOLS_ROOT        "Vircon32/v32tools")
    set(V32CC_DEFAULT_BINDIR    "${CMAKE_INSTALL_BINDIR}")
    set(V32CC_DEFAULT_MANROOT   "${CMAKE_INSTALL_MANDIR}")
    set(V32CC_DEFAULT_DOCDIR    "${CMAKE_INSTALL_DATADIR}/doc/v32cc")
endif()
set(V32CC_DEFAULT_INCLUDEDIR    "${V32CC_TOOLS_ROOT}/include/v32cc")
set(V32CC_DEFAULT_LIBRARYDIR    "${V32CC_TOOLS_ROOT}/library/v32cc")

set(V32CC_INSTALL_BINDIR "${V32CC_DEFAULT_BINDIR}" CACHE STRING
    "Where the v32cc executable is installed (relative to CMAKE_INSTALL_PREFIX)")
set(V32CC_INSTALL_INCLUDEDIR "${V32CC_DEFAULT_INCLUDEDIR}" CACHE STRING
    "Where inc/ (the C headers) goes, relative to CMAKE_INSTALL_PREFIX or absolute; compiled into v32cc")
set(V32CC_INSTALL_LIBRARYDIR "${V32CC_DEFAULT_LIBRARYDIR}" CACHE STRING
    "Where the libc*.v32a archives go, relative to CMAKE_INSTALL_PREFIX or absolute; compiled into v32cc")
set(V32CC_INSTALL_MANROOT "${V32CC_DEFAULT_MANROOT}" CACHE STRING
    "Manual tree: man1/ and man3/ pages go under it (relative to CMAKE_INSTALL_PREFIX)")
set(V32CC_INSTALL_DOCDIR "${V32CC_DEFAULT_DOCDIR}" CACHE STRING
    "Where the README and docs/ are installed (relative to CMAKE_INSTALL_PREFIX; empty = not installed)")

# The absolute directories v32cc is built to search.
#
if(IS_ABSOLUTE "${V32CC_INSTALL_INCLUDEDIR}")
    set(V32CC_INCLUDE_PATH "${V32CC_INSTALL_INCLUDEDIR}")
else()
    set(V32CC_INCLUDE_PATH "${CMAKE_INSTALL_PREFIX}/${V32CC_INSTALL_INCLUDEDIR}")
endif()
if(IS_ABSOLUTE "${V32CC_INSTALL_LIBRARYDIR}")
    set(V32CC_LIBRARY_PATH "${V32CC_INSTALL_LIBRARYDIR}")
else()
    set(V32CC_LIBRARY_PATH "${CMAKE_INSTALL_PREFIX}/${V32CC_INSTALL_LIBRARYDIR}")
endif()

# ----------------------------------------------------------------------------
#   SOURCE FILES (the list is the base Makefile's SRCS)
# ----------------------------------------------------------------------------

set(V32CC_NAMES util stages tokenize preprocess v32synth tmx type parse_expr parse_grammar parse_decl parse_init
                parse_stmt parse_atomic parse_wide lint buildscript link gen clobbers objfile)
set(V32CC_SRC "")
foreach(n IN LISTS V32CC_NAMES)
    list(APPEND V32CC_SRC "src/${n}.c")
endforeach()
file(GLOB V32CC_HEADERS "${CMAKE_CURRENT_SOURCE_DIR}/inc/v32cc.h" "${CMAKE_CURRENT_SOURCE_DIR}/src/*.h")

set(V32CC_BIN_DIR "${CMAKE_CURRENT_BINARY_DIR}/bin")
set(V32CC_LIB_OUT "${V32CC_BIN_DIR}/lib")        # next to the program, where it looks first

# The objects shared by the compiler and the stage programs; main.c is separate
# because the stages differ in it.
add_library(v32cc_core OBJECT ${V32CC_SRC} ${V32CC_HEADERS})

option(V32CC_BUILD_STAGES "Also build the stage programs v32cpp, v32cc1, v32ld and the driver v32cc-driver (for the stage tests)" OFF)

function(v32cc_main target stage)
    add_library(${target} OBJECT src/main.c)
    target_compile_definitions(${target} PRIVATE
        "V32CC_INCDIR=\"${V32CC_INCLUDE_PATH}\""
        "V32CC_LIBDIR=\"${V32CC_LIBRARY_PATH}\""
        "V32CC_STAGE=${stage}")
endfunction()

# inc/ holds the Vircon32 target's own stddef.h, stdint.h, ...: it must be
# reachable by "quoted" includes only (-iquote, as the Makefile), never by -I,
# or it would shadow the host's headers.
set(V32CC_IQUOTE -iquote "${CMAKE_CURRENT_SOURCE_DIR}/inc")

v32cc_main(v32cc_main_all 0)
if(V32CC_BUILD_STAGES)
    v32cc_main(v32cc_main_cpp 1)
    v32cc_main(v32cc_main_cc1 2)
    v32cc_main(v32cc_main_ld  3)
    v32cc_main(v32cc_main_drv 4)
endif()

set(_main_targets v32cc_main_all)
if(V32CC_BUILD_STAGES)
    list(APPEND _main_targets v32cc_main_cpp v32cc_main_cc1 v32cc_main_ld v32cc_main_drv)
endif()
foreach(t IN LISTS _main_targets)
endforeach()
foreach(t v32cc_core ${_main_targets})
    set_target_properties(${t} PROPERTIES C_STANDARD 99 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
    target_compile_options(${t} PRIVATE ${V32CC_IQUOTE})
endforeach()

# Warning and section flags, matching the base Makefile
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    foreach(t v32cc_core ${_main_targets})
        target_compile_options(${t} PRIVATE
            -ffunction-sections -fdata-sections -Wall -Wextra
            -Wno-unused-parameter -Wno-missing-field-initializers)
    endforeach()
endif()

# ----------------------------------------------------------------------------
#   EXECUTABLES
# ----------------------------------------------------------------------------

function(v32cc_program name main_target)
    add_executable(${name} $<TARGET_OBJECTS:${main_target}> $<TARGET_OBJECTS:v32cc_core>)
    set_target_properties(${name} PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${V32CC_BIN_DIR}")
    if(UNIX)
        target_link_libraries(${name} PRIVATE m)
    endif()
    # drop the code the stage's main() cannot reach (the base Makefile's GCFLAG)
    if(TARGET_OS STREQUAL "mac")
        target_link_options(${name} PRIVATE -Wl,-dead_strip)
    elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
        target_link_options(${name} PRIVATE -Wl,--gc-sections)
    endif()
    # MinGW: link the C runtime support statically, so the installed .exe needs
    # no MinGW DLLs next to it.
    if(MINGW AND V32CC_STATIC_MINGW)
        target_link_options(${name} PRIVATE -static)
    endif()
endfunction()

option(V32CC_STATIC_MINGW "Statically link MinGW runtime libraries" ON)

v32cc_program(v32cc v32cc_main_all)
if(V32CC_BUILD_STAGES)
    v32cc_program(v32cpp v32cc_main_cpp)
    v32cc_program(v32cc1 v32cc_main_cc1)
    v32cc_program(v32ld  v32cc_main_ld)
    if(NOT TARGET_OS STREQUAL "windows")          # the driver needs fork and pipe
        v32cc_program(v32cc-driver v32cc_main_drv)
    endif()
endif()

# ----------------------------------------------------------------------------
#   THE C LIBRARY (libc/*.c, compiled by the v32cc just built, once per assembly syntax)
# ----------------------------------------------------------------------------

file(GLOB V32CC_LIBC_SRCS CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/libc/*.c")
list(SORT V32CC_LIBC_SRCS)
file(GLOB_RECURSE V32CC_LIBC_HDRS CONFIGURE_DEPENDS
     "${CMAKE_CURRENT_SOURCE_DIR}/inc/*.h" "${CMAKE_CURRENT_SOURCE_DIR}/libc/*.h")
list(REMOVE_ITEM V32CC_LIBC_HDRS "${CMAKE_CURRENT_SOURCE_DIR}/inc/v32cc.h")

set(V32CC_LIBC_ALL "")
foreach(f IN LISTS V32CC_LIBC_SRCS)
    get_filename_component(n "${f}" NAME_WE)
    list(APPEND V32CC_LIBC_ALL ${n})
endforeach()
# a bare cartridge draws curses and the terminal itself (curses_term, term); under v32nix the kernel owns the console and
# curses writes to the tty (curses_tty): the two libraries differ in those three files
set(V32CC_LIBC_NAMES     ${V32CC_LIBC_ALL})
list(REMOVE_ITEM V32CC_LIBC_NAMES curses_tty)
set(V32CC_LIBC_NIX_NAMES ${V32CC_LIBC_ALL})
list(REMOVE_ITEM V32CC_LIBC_NIX_NAMES term curses_term)

# objects: enhanced and --standard syntax
# The build-tree compiler (build-cmake/bin/v32cc) looks for its headers at ../inc
# like the Makefile's bin/v32cc does -- its compiled-in install path does not exist
# yet -- so the tree gets a copy of inc/ beside bin/. (Copied again when a header
# changes; the stamp keeps the library objects waiting for it.)
set(V32CC_INC_STAMP "${CMAKE_CURRENT_BINARY_DIR}/inc.stamp")
file(GLOB_RECURSE V32CC_INC_ALL CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/inc/*")
add_custom_command(
    OUTPUT  "${V32CC_INC_STAMP}"
    COMMAND "${CMAKE_COMMAND}" -E remove_directory "${CMAKE_CURRENT_BINARY_DIR}/inc"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/inc" "${CMAKE_CURRENT_BINARY_DIR}/inc"
    COMMAND "${CMAKE_COMMAND}" -E touch "${V32CC_INC_STAMP}"
    DEPENDS ${V32CC_INC_ALL}
    COMMENT "v32cc: headers into the build tree"
    VERBATIM)
add_custom_target(v32cc_inc ALL DEPENDS "${V32CC_INC_STAMP}")

set(V32CC_OBJ_enhanced "")
set(V32CC_OBJ_standard "")
set(V32CC_OBJ_ll64 "")
set(V32CC_OBJ_ll64-standard "")
# ll64, ll64-standard: the C library once more with a 64-bit long long (--long-long=64, docs/LONGLONG.md)
foreach(syntax enhanced standard ll64 ll64-standard)
    set(extra "")
    if(syntax STREQUAL "standard")
        set(extra --standard)
    elseif(syntax STREQUAL "ll64")
        set(extra --long-long=64)
    elseif(syntax STREQUAL "ll64-standard")
        set(extra --long-long=64 --standard)
    endif()
    foreach(n IN LISTS V32CC_LIBC_ALL)
        set(out "${CMAKE_CURRENT_BINARY_DIR}/libc/${syntax}/${n}.v32o")
        add_custom_command(
            OUTPUT  "${out}"
            COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/libc/${syntax}"
            COMMAND v32cc -c --hosted --null 0 ${extra} -w "${CMAKE_CURRENT_SOURCE_DIR}/libc/${n}.c" -o "${out}"
            DEPENDS v32cc "${V32CC_INC_STAMP}" "${CMAKE_CURRENT_SOURCE_DIR}/libc/${n}.c" ${V32CC_LIBC_HDRS}
            COMMENT "v32cc libc (${syntax}): ${n}"
            VERBATIM)
        list(APPEND V32CC_OBJ_${syntax} "${out}")
    endforeach()
endforeach()

function(v32cc_archive archive syntax names)
    set(objs "")
    foreach(n IN LISTS names)
        list(APPEND objs "${CMAKE_CURRENT_BINARY_DIR}/libc/${syntax}/${n}.v32o")
    endforeach()
    add_custom_command(
        OUTPUT  "${V32CC_LIB_OUT}/${archive}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${V32CC_LIB_OUT}"
        COMMAND v32cc --archive -o "${V32CC_LIB_OUT}/${archive}" ${objs}
        DEPENDS v32cc ${objs}
        COMMENT "v32cc libc: ${archive}"
        VERBATIM)
endfunction()

v32cc_archive(libc.v32a            enhanced "${V32CC_LIBC_NAMES}")
v32cc_archive(libc-std.v32a        standard "${V32CC_LIBC_NAMES}")
v32cc_archive(libc-v32nix.v32a     enhanced "${V32CC_LIBC_NIX_NAMES}")
v32cc_archive(libc-v32nix-std.v32a standard "${V32CC_LIBC_NIX_NAMES}")
v32cc_archive(libc-ll64.v32a              ll64          "${V32CC_LIBC_NAMES}")
v32cc_archive(libc-ll64-std.v32a          ll64-standard "${V32CC_LIBC_NAMES}")
v32cc_archive(libc-v32nix-ll64.v32a       ll64          "${V32CC_LIBC_NIX_NAMES}")
v32cc_archive(libc-v32nix-ll64-std.v32a   ll64-standard "${V32CC_LIBC_NIX_NAMES}")

# one-object run-time archives (the Makefile's LIBV32LL_A and LIBV32TLSF_A):
#   v32cc_rtlib(archive objdir source flags...)
function(v32cc_rtlib archive objdir src)
    get_filename_component(n "${src}" NAME_WE)
    set(obj "${CMAKE_CURRENT_BINARY_DIR}/rtlib/${objdir}/${n}.v32o")
    add_custom_command(
        OUTPUT  "${obj}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/rtlib/${objdir}"
        COMMAND v32cc -c ${ARGN} -w "${CMAKE_CURRENT_SOURCE_DIR}/rtlib/${src}" -o "${obj}"
        DEPENDS v32cc "${V32CC_INC_STAMP}" "${CMAKE_CURRENT_SOURCE_DIR}/rtlib/${src}" ${V32CC_LIBC_HDRS}
        COMMENT "v32cc rtlib (${objdir}): ${n}"
        VERBATIM)
    add_custom_command(
        OUTPUT  "${V32CC_LIB_OUT}/${archive}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${V32CC_LIB_OUT}"
        COMMAND v32cc --archive -o "${V32CC_LIB_OUT}/${archive}" "${obj}"
        DEPENDS v32cc "${obj}"
        COMMENT "v32cc libc: ${archive}"
        VERBATIM)
endfunction()

# --long-long=64: the long long operations
v32cc_rtlib(libv32ll.v32a               enhanced          v32ll.c       --long-long=64)
v32cc_rtlib(libv32ll-std.v32a           standard          v32ll.c       --long-long=64 --standard)
# --malloc=tlsf (docs/TLSF.md): bare console, for NULL -1 and NULL 0, and the hosted entry points
v32cc_rtlib(libv32tlsf.v32a             tlsf/bare         tlsf_bare.c)
v32cc_rtlib(libv32tlsf-std.v32a         tlsf/bare-std     tlsf_bare.c   --standard)
v32cc_rtlib(libv32tlsf-null0.v32a       tlsf/null0        tlsf_bare.c   --null 0)
v32cc_rtlib(libv32tlsf-null0-std.v32a   tlsf/null0-std    tlsf_bare.c   --null 0 --standard)
v32cc_rtlib(libv32tlsf-hosted.v32a      tlsf/hosted       tlsf_hosted.c --hosted --null 0)
v32cc_rtlib(libv32tlsf-hosted-std.v32a  tlsf/hosted-std   tlsf_hosted.c --hosted --null 0 --standard)

set(V32CC_LIBC_ARCHIVES "")
foreach(a libc libc-std libc-v32nix libc-v32nix-std
          libc-ll64 libc-ll64-std libc-v32nix-ll64 libc-v32nix-ll64-std
          libv32ll libv32ll-std
          libv32tlsf libv32tlsf-std libv32tlsf-null0 libv32tlsf-null0-std libv32tlsf-hosted libv32tlsf-hosted-std)
    list(APPEND V32CC_LIBC_ARCHIVES "${V32CC_LIB_OUT}/${a}.v32a")
endforeach()
add_custom_target(v32cc_libc ALL DEPENDS ${V32CC_LIBC_ARCHIVES})

# ----------------------------------------------------------------------------
#   SHOW BUILD INFORMATION IN PRETTY FORMAT
# ----------------------------------------------------------------------------

message(STATUS "******** v32cc ********")
message(STATUS "Version: ${V32CC_VERSION}")
if(NOT TARGET_OS STREQUAL "mac")
    message(STATUS "Target OS: ${TARGET_OS} ${TARGET_BITS}bit")
else()
    message(STATUS "Target OS: ${TARGET_OS} ${TARGET_BITS}bit (SDK: ${CMAKE_OSX_SYSROOT})")
endif()
message(STATUS "Compiler: ${CMAKE_C_COMPILER}")
if(CMAKE_CONFIGURATION_TYPES)
    message(STATUS "Build type: (chosen at build time)")
else()
    message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
endif()
message(STATUS "Install prefix: ${CMAKE_INSTALL_PREFIX}")
message(STATUS " * executable   -> ${V32CC_INSTALL_BINDIR}")
message(STATUS " * headers      -> ${V32CC_INSTALL_INCLUDEDIR} (compiled in: ${V32CC_INCLUDE_PATH})")
message(STATUS " * libc archives-> ${V32CC_INSTALL_LIBRARYDIR} (compiled in: ${V32CC_LIBRARY_PATH})")
message(STATUS " * manual pages -> ${V32CC_INSTALL_MANROOT}/man1, man3")
if(V32CC_INSTALL_DOCDIR)
    message(STATUS " * documents    -> ${V32CC_INSTALL_DOCDIR}")
endif()

# ----------------------------------------------------------------------------
#   DEFINE THE INSTALL PROCESS
# ----------------------------------------------------------------------------

# On Windows the DLLs the programs load from the toolchain (none when they are
# linked -static) are installed beside them: cmake/V32WindowsRuntime.cmake.
# CMake does not do this when cross-compiling (from Linux, say).
if(WIN32 AND NOT CMAKE_CROSSCOMPILING)
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/V32WindowsRuntime.cmake")
    install(TARGETS v32cc
            RUNTIME_DEPENDENCIES ${V32_WINDOWS_RUNTIME_OPTIONS}
            RUNTIME DESTINATION "${V32CC_INSTALL_BINDIR}"
            COMPONENT binaries)
else()
    install(TARGETS v32cc
            RUNTIME DESTINATION "${V32CC_INSTALL_BINDIR}"
            COMPONENT binaries)
endif()

# the headers: the whole inc/ tree except the compiler's own v32cc.h
install(DIRECTORY inc/
        DESTINATION "${V32CC_INSTALL_INCLUDEDIR}"
        COMPONENT headers
        FILES_MATCHING PATTERN "*"
        PATTERN "v32cc.h" EXCLUDE)

install(FILES ${V32CC_LIBC_ARCHIVES}
        DESTINATION "${V32CC_INSTALL_LIBRARYDIR}"
        COMPONENT library)

file(GLOB V32CC_MAN1 CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/man/man1/*.1")
file(GLOB V32CC_MAN3 CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/man/man3/*.3")
if(V32CC_MAN1)
    install(FILES ${V32CC_MAN1} DESTINATION "${V32CC_INSTALL_MANROOT}/man1" COMPONENT documentation)
endif()
if(V32CC_MAN3)
    install(FILES ${V32CC_MAN3} DESTINATION "${V32CC_INSTALL_MANROOT}/man3" COMPONENT documentation)
endif()
# the Spanish and French section 1 pages, in the manual root's per-language trees (man/es/man1, man/fr/man1); the
# library pages (section 3) are English only
foreach(lang es fr)
    file(GLOB V32CC_MAN1_${lang} CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/man/${lang}/man1/*.1")
    if(V32CC_MAN1_${lang})
        install(FILES ${V32CC_MAN1_${lang}} DESTINATION "${V32CC_INSTALL_MANROOT}/${lang}/man1" COMPONENT documentation)
    endif()
endforeach()

if(V32CC_INSTALL_DOCDIR)
    # docs/*.md includes the translations (USAGE.es.md, USAGE.fr.md) when they exist, README.*.md likewise
    file(GLOB V32CC_DOC_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/docs/*.md")
    file(GLOB V32CC_README_FILES CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/README*.md")
    install(FILES ${V32CC_README_FILES} LICENSE CHANGES.md ${V32CC_DOC_FILES}
            DESTINATION "${V32CC_INSTALL_DOCDIR}"
            COMPONENT documentation)
endif()

if(TARGET_OS STREQUAL "windows")
    install(CODE "message(STATUS \"v32cc: add ${CMAKE_INSTALL_PREFIX}/${V32CC_INSTALL_BINDIR} to your PATH\")")
endif()

# `cmake --build <dir> --target uninstall` removes whatever the last install
# put down (CMake has no built-in uninstall; this replays install_manifest.txt),
# then the directories that leaves empty.
#
if(TARGET_OS STREQUAL "windows")
    set(V32CC_UNIX_VIRCON32_DIR "")                              # that is the prefix
else()
    set(V32CC_UNIX_VIRCON32_DIR "${CMAKE_INSTALL_PREFIX}/Vircon32")
endif()
if(NOT TARGET uninstall)
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/cmake/cmake_uninstall.cmake.in"
        "${CMAKE_CURRENT_BINARY_DIR}/cmake_uninstall.cmake"
        @ONLY)
    add_custom_target(uninstall
        COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_BINARY_DIR}/cmake_uninstall.cmake"
        COMMENT "Uninstalling v32cc")
endif()

# ----------------------------------------------------------------------------
#   TESTS (ctest)
# ----------------------------------------------------------------------------

# The checks of the Makefile's `make check` that need nothing but Python 3 (and
# `make` for the man page lint): the version string, the language-coverage map,
# link diagnostics, the man pages, and -- with -DV32CC_BUILD_STAGES=ON -- the
# stages as a pipeline and the hint / debug-marker output. `make test` (the
# self-checking programs run on a simulated console) also needs the stock
# `assemble` and v32sim's vrun: run it from the base Makefile.
#
option(BUILD_TESTING "Define the ctest tests" ON)
if(BUILD_TESTING)
    enable_testing()
    add_test(NAME version COMMAND v32cc --version)
    set_tests_properties(version PROPERTIES PASS_REGULAR_EXPRESSION "${V32CC_VERSION}")

    find_package(Python3 COMPONENTS Interpreter)
    set(V32CC_WORK "${CMAKE_CURRENT_BINARY_DIR}/work")
    if(Python3_Interpreter_FOUND)
        foreach(d linkerr symlinks outdirs asmlabels constinit tagtype limits tilemap stages hints debuginfo)
            file(MAKE_DIRECTORY "${V32CC_WORK}/${d}")
        endforeach()
        add_test(NAME coverage
                 COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/coverage.py"
                         "$<TARGET_FILE:v32cc>" --check "${CMAKE_CURRENT_SOURCE_DIR}/tests/coverage_expect.json")
        add_test(NAME linkerr
                 COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/linkerr.py"
                         "$<TARGET_FILE:v32cc>" "${V32CC_WORK}/linkerr")
        add_test(NAME outdirs
                 COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/outdirs.py"
                         "$<TARGET_FILE:v32cc>" "${V32CC_WORK}/outdirs")
        add_test(NAME asmlabels
                 COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/asmlabels.py"
                         "$<TARGET_FILE:v32cc>" "${V32CC_WORK}/asmlabels")
        add_test(NAME constinit
                 COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/constinit.py"
                         "$<TARGET_FILE:v32cc>" "${V32CC_WORK}/constinit")
        add_test(NAME tagtype
                 COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/tagtype.py"
                         "$<TARGET_FILE:v32cc>" "${V32CC_WORK}/tagtype")
        add_test(NAME limits
                 COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/limits.py"
                         "$<TARGET_FILE:v32cc>" "${V32CC_WORK}/limits")
        add_test(NAME tilemap
                 COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/tilemap.py"
                         "$<TARGET_FILE:v32cc>" "${V32CC_WORK}/tilemap")
        add_test(NAME synth
                 COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/synth.py"
                         "$<TARGET_FILE:v32cc>" "${V32CC_WORK}/synth")
        if(UNIX)
            add_test(NAME symlinks
                     COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/symlinks.py"
                             "$<TARGET_FILE:v32cc>" "${V32CC_WORK}/symlinks")
        endif()
        if(V32CC_BUILD_STAGES AND TARGET v32cc-driver)
            add_test(NAME stages
                     COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/stages.py"
                             "${V32CC_BIN_DIR}" "${V32CC_WORK}/stages")
            add_test(NAME hints
                     COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/hints.py"
                             "${V32CC_BIN_DIR}" "${V32CC_WORK}/hints")
            add_test(NAME debuginfo
                     COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/debuginfo.py"
                             "${V32CC_BIN_DIR}" "${V32CC_WORK}/debuginfo" "" "")
        endif()
    endif()
    # the man page lint lives in the Makefile (it needs only sh and awk)
    find_program(V32CC_MAKE NAMES gmake make mingw32-make)
    if(V32CC_MAKE AND UNIX)
        add_test(NAME mancheck
                 COMMAND "${V32CC_MAKE}" -C "${CMAKE_CURRENT_SOURCE_DIR}" mancheck)
    endif()
endif()

# ----------------------------------------------------------------------------
#   DEFINE THE PACKAGE CREATION WITH CPACK
# ----------------------------------------------------------------------------

set(CPACK_PACKAGE_NAME "v32cc")
set(CPACK_PACKAGE_VENDOR "Matthew Haas")
set(CPACK_PACKAGE_CONTACT "Matthew Haas")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "C compiler and C library for the Vircon32 fantasy console")
set(CPACK_PACKAGE_HOMEPAGE_URL "https://github.com/wedge1020/v32cc")
set(CPACK_PACKAGE_FILE_NAME "v32cc-${V32CC_VERSION}-${TARGET_OS}${TARGET_BITS}")
set(CPACK_RESOURCE_FILE_README "${CMAKE_CURRENT_SOURCE_DIR}/README.md")
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
    set(CPACK_RESOURCE_FILE_LICENSE "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE")
endif()

if(TARGET_OS STREQUAL "linux")
    set(CPACK_PACKAGING_INSTALL_PREFIX "${CMAKE_INSTALL_PREFIX}")
    set(CPACK_DEBIAN_PACKAGE_MAINTAINER "Matthew Haas")
    set(CPACK_DEBIAN_PACKAGE_SECTION "devel")
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS OFF)
    set(CPACK_RPM_PACKAGE_GROUP "Development/Tools")
    set(CPACK_RPM_PACKAGE_AUTOREQ ON)
    set(CPACK_GENERATOR "TGZ")
    find_program(V32CC_DPKG_DEB dpkg-deb)
    if(V32CC_DPKG_DEB)
        list(APPEND CPACK_GENERATOR "DEB")
    endif()
    find_program(V32CC_RPMBUILD rpmbuild)
    if(V32CC_RPMBUILD)
        list(APPEND CPACK_GENERATOR "RPM")
    endif()
elseif(TARGET_OS STREQUAL "windows")
    set(CPACK_GENERATOR "ZIP")
else()
    set(CPACK_GENERATOR "TGZ")
endif()

include(CPack)
