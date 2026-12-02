# ================================
# Botan amalgamation generator
# ================================
# MAINTAINER TOOL. It is NOT needed to build NoisePQC++, and no CMakeLists.txt
# includes it. The Botan amalgamations are committed in
# third_party/botan/plat_*/botan_all.{h,cpp}; a normal build only compiles
# them and needs neither Python nor network access.
#
# This script regenerates those files for all platforms, on one machine, from
# the pinned Botan release tarball. Run it on macOS or Linux; it refuses to
# run on a Windows host. The release, the module list and the platform table
# are in third_party/botan/BotanPlatforms.cmake.
#
# Usage (script mode, from any directory):
#
#   cmake [-D<option>=<value> ...] -P third_party/botan/RegenerateBotan.cmake
#
# By default it only VERIFIES: it generates into a work directory, compares
# the result with the committed files and changes nothing under third_party/.
#
# Exit code: 0  every generated file matches the committed one (or, with
#               -DWRITE=ON, the files were written)
#            3  at least one file differs
#            1  any error (download, hash, Python, configure.py, bad option)
#
# Options:
#   -DPYTHON=<path>         Python interpreter. Default: the first python3 on PATH.
#   -DOUT_DIR=<dir>         Also keep the generated files there:
#                           <dir>/plat_*/botan_all.{h,cpp} and <dir>/MANIFEST.
#   -DBOTAN_TARBALL=<file>  Use this tarball instead of downloading one.
#                           Its SHA-256 is checked either way.
#   -DWORK_DIR=<dir>        Scratch directory. Default: <repo>/out/botan-regen.
#                           The script deletes src/ and rows/ inside it, so
#                           it accepts only a directory that is new, empty or
#                           left by an earlier run (it holds regenerate.lock),
#                           and never the repository root or a directory
#                           above it.
#   -DWRITE=ON              Replace third_party/botan/plat_*/botan_all.{h,cpp}
#                           and write third_party/botan/MANIFEST. Refused if
#                           the amalgamations or MANIFEST have uncommitted
#                           changes, or if git cannot tell.
#   -DFORCE=ON              With -DWRITE=ON: write even then.
#   -DBOTAN_VERSION=<x.y.z> Another Botan release (needs -DBOTAN_SHA256=).
#   -DBOTAN_SHA256=<hex>    Expected SHA-256 of the tarball.
#   -DEXTRA_MODULES=<a,b>   Modules appended to the enabled list.
#   -DPOLICY_FILE=<file>    Module policy file. It is copied into the extracted
#                           Botan tree and selected with --module-policy.
#                           Default: the pinned file named in
#                           third_party/botan/BotanPlatforms.cmake.
#                           -DPOLICY_FILE=none runs without a policy file.
#
# Relative paths are relative to the directory cmake is started in.

cmake_minimum_required(VERSION 4.4)

if(NOT CMAKE_SCRIPT_MODE_FILE)
    message(FATAL_ERROR
        "RegenerateBotan.cmake is a maintainer script. Run it with "
        "'cmake -P third_party/botan/RegenerateBotan.cmake'; do not include() it.")
endif()

# Botan's configure.py writes CRLF line endings and backslash paths on a
# Windows host, so the generated files would differ from the committed ones.
# The Windows amalgamation (plat_win_x86) is generated on macOS or Linux too.
if(CMAKE_HOST_WIN32)
    message(FATAL_ERROR
        "RegenerateBotan.cmake runs on macOS or Linux only. On a Windows host "
        "Botan's configure.py writes different bytes (CRLF line endings, "
        "backslash paths). Nothing was generated or written.")
endif()

set(GENERATOR_PATH "third_party/botan/RegenerateBotan.cmake")
set(INVOCATION_DIR "${CMAKE_BINARY_DIR}")
# The script is in third_party/botan/, two levels below the repository root.
cmake_path(GET CMAKE_CURRENT_LIST_DIR PARENT_PATH REPO_ROOT)
cmake_path(GET REPO_ROOT PARENT_PATH REPO_ROOT)
set(THIRD_PARTY_DIR "${REPO_ROOT}/third_party")
set(BOTAN_DIR "${THIRD_PARTY_DIR}/botan")
set(AMALGAMATION_FILES botan_all.h botan_all.cpp)

include("${CMAKE_CURRENT_LIST_DIR}/BotanPlatforms.cmake")

# ================================
# Helpers
# ================================

# Turn a path from the command line into an absolute CMake-style path.
function(regen_absolute_path VAR)
    cmake_path(SET RESULT NORMALIZE "${${VAR}}")
    cmake_path(ABSOLUTE_PATH RESULT BASE_DIRECTORY "${INVOCATION_DIR}" NORMALIZE)
    set(${VAR} "${RESULT}" PARENT_SCOPE)
endfunction()

# Fail if DIR is third_party/ or inside it. Only -DWRITE=ON writes there, and
# only the amalgamations and MANIFEST.
function(regen_require_outside_third_party OPTION_NAME DIR)
    cmake_path(IS_PREFIX THIRD_PARTY_DIR "${DIR}" NORMALIZE IS_INSIDE)
    if(IS_INSIDE)
        message(FATAL_ERROR "-D${OPTION_NAME}=${DIR} is inside ${THIRD_PARTY_DIR}. Choose a directory outside third_party/.")
    endif()
endfunction()

# Set ${OUT_VAR} to DIR with symbolic links resolved. A path that does not
# exist is returned as it is.
function(regen_real_path OUT_VAR DIR)
    if(EXISTS "${DIR}")
        file(REAL_PATH "${DIR}" DIR)
    endif()
    set(${OUT_VAR} "${DIR}" PARENT_SCOPE)
endfunction()

# The script deletes src/ and rows/ inside the work directory. Fail unless DIR
# is new, empty, or left by an earlier run (it holds regenerate.lock, the file
# this script creates there). The repository root and the directories above it
# are never accepted.
function(regen_require_own_work_dir DIR)
    if(NOT EXISTS "${DIR}")
        return()
    endif()
    regen_real_path(DIR_REAL "${DIR}")
    regen_real_path(REPO_ROOT_REAL "${REPO_ROOT}")
    cmake_path(IS_PREFIX DIR_REAL "${REPO_ROOT_REAL}" NORMALIZE HOLDS_REPO)
    if(HOLDS_REPO)
        message(FATAL_ERROR
            "-DWORK_DIR=${DIR} is the repository root or a directory above it. "
            "The script deletes src/ and rows/ inside its work directory. "
            "Nothing was created or deleted.")
    endif()
    if(NOT IS_DIRECTORY "${DIR}")
        message(FATAL_ERROR "-DWORK_DIR=${DIR} exists and is not a directory. Nothing was created or deleted.")
    endif()
    if(EXISTS "${DIR}/regenerate.lock")
        return()
    endif()
    # "*" also matches hidden entries. The characters *, ?, [ and ] in the
    # directory's own path are taken literally.
    string(REGEX REPLACE "([][*?])" "[\\1]" DIR_PATTERN "${DIR}")
    file(GLOB ENTRIES LIST_DIRECTORIES TRUE "${DIR_PATTERN}/*")
    if(NOT ENTRIES STREQUAL "")
        message(FATAL_ERROR
            "-DWORK_DIR=${DIR} is not empty and was not created by this script "
            "(it has no regenerate.lock). The script deletes src/ and rows/ "
            "inside its work directory. Nothing was created or deleted. Give a "
            "new or an empty directory.")
    endif()
endfunction()

# Are the amalgamations and MANIFEST (what -DWRITE=ON overwrites) free of
# uncommitted changes? Sets ${OUT_REASON} to an empty string if git says they
# are clean, otherwise to the reason (including "git cannot tell").
function(regen_botan_tree_state OUT_REASON)
    find_program(GIT_EXE NAMES git NO_CACHE)
    if(NOT GIT_EXE)
        set(${OUT_REASON} "git was not found, so the state of the amalgamations or MANIFEST is unknown" PARENT_SCOPE)
        return()
    endif()
    # The repository git finds must be this checkout, not one that contains it
    # (an exported tree unpacked inside another repository).
    execute_process(
        COMMAND "${GIT_EXE}" -C "${REPO_ROOT}" rev-parse --show-toplevel
        RESULT_VARIABLE RC OUTPUT_VARIABLE TOPLEVEL ERROR_VARIABLE ERR
        OUTPUT_STRIP_TRAILING_WHITESPACE)
    if(NOT RC STREQUAL "0")
        set(${OUT_REASON} "${REPO_ROOT} is not a git checkout, so the state of the amalgamations or MANIFEST is unknown" PARENT_SCOPE)
        return()
    endif()
    file(REAL_PATH "${TOPLEVEL}" TOPLEVEL_REAL)
    file(REAL_PATH "${REPO_ROOT}" REPO_ROOT_REAL)
    if(NOT TOPLEVEL_REAL STREQUAL REPO_ROOT_REAL)
        set(${OUT_REASON} "${REPO_ROOT} is not the top of a git checkout (git finds ${TOPLEVEL}), so the state of the amalgamations or MANIFEST is unknown" PARENT_SCOPE)
        return()
    endif()
    execute_process(
        COMMAND "${GIT_EXE}" -C "${REPO_ROOT}" status --porcelain --untracked-files=all -- "third_party/botan/plat_*" third_party/botan/MANIFEST
        RESULT_VARIABLE RC OUTPUT_VARIABLE CHANGES ERROR_VARIABLE ERR)
    if(NOT RC STREQUAL "0")
        set(${OUT_REASON} "git status failed (${RC}): ${ERR}" PARENT_SCOPE)
    elseif(NOT CHANGES STREQUAL "")
        set(${OUT_REASON} "the amalgamations or MANIFEST have uncommitted changes:\n${CHANGES}" PARENT_SCOPE)
    else()
        set(${OUT_REASON} "" PARENT_SCOPE)
    endif()
endfunction()

# Read configure.py's log. Prints every WARNING or ERROR line except the one
# expected warning, and returns the "Loading modules" list and whether the
# expected warning was there.
function(regen_scan_log LOG_VAR ROW_NAME EXPECTED_WARNING OUT_LOADED OUT_EXPECTED_SEEN)
    # A CMake list cannot hold these characters; the log file keeps the original text.
    set(TEXT "${${LOG_VAR}}")
    string(REPLACE "\\" "/" TEXT "${TEXT}")
    string(REPLACE ";" "," TEXT "${TEXT}")
    string(REPLACE "[" "(" TEXT "${TEXT}")
    string(REPLACE "]" ")" TEXT "${TEXT}")
    string(REPLACE "\n" ";" LINES "${TEXT}")
    set(LOADED "")
    set(EXPECTED_SEEN FALSE)
    foreach(LINE IN LISTS LINES)
        if(LINE MATCHES "^ *INFO: Loading modules: (.*)$")
            set(LOADED "${CMAKE_MATCH_1}")
        elseif(LINE MATCHES "^ *(WARNING|ERROR|CRITICAL): ")
            string(STRIP "${LINE}" LINE)
            if(LINE STREQUAL EXPECTED_WARNING)
                set(EXPECTED_SEEN TRUE)
            else()
                message(WARNING "${ROW_NAME}: configure.py said: ${LINE}")
            endif()
        endif()
    endforeach()
    set(${OUT_LOADED} "${LOADED}" PARENT_SCOPE)
    set(${OUT_EXPECTED_SEEN} "${EXPECTED_SEEN}" PARENT_SCOPE)
endfunction()

# ================================
# Options
# ================================

# An option given with an empty value counts as not given. A -D value of a
# script-mode run is a cache entry, so both are removed.
foreach(OPTION_NAME IN ITEMS PYTHON OUT_DIR BOTAN_TARBALL WORK_DIR BOTAN_VERSION EXTRA_MODULES POLICY_FILE)
    if(DEFINED ${OPTION_NAME} AND "${${OPTION_NAME}}" STREQUAL "")
        unset(${OPTION_NAME})
        unset(${OPTION_NAME} CACHE)
    endif()
endforeach()

if(FORCE AND NOT WRITE)
    message(FATAL_ERROR "-DFORCE=ON has a meaning only together with -DWRITE=ON.")
endif()

if(DEFINED BOTAN_VERSION AND NOT BOTAN_VERSION STREQUAL BOTAN_PINNED_VERSION)
    if(NOT BOTAN_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
        message(FATAL_ERROR "-DBOTAN_VERSION=${BOTAN_VERSION} is not a version of the form x.y.z.")
    endif()
    if(NOT DEFINED BOTAN_SHA256)
        message(FATAL_ERROR
            "-DBOTAN_VERSION=${BOTAN_VERSION} is not the pinned ${BOTAN_PINNED_VERSION}, "
            "so the pinned hash does not apply. Give -DBOTAN_SHA256=<sha256 of the tarball> too.")
    endif()
    string(REPLACE "@BOTAN_VERSION@" "${BOTAN_VERSION}" BOTAN_URL "${BOTAN_URL_TEMPLATE}")
else()
    set(BOTAN_VERSION "${BOTAN_PINNED_VERSION}")
    set(BOTAN_URL "${BOTAN_PINNED_URL}")
    if(NOT DEFINED BOTAN_SHA256)
        set(BOTAN_SHA256 "${BOTAN_PINNED_SHA256}")
    endif()
endif()
string(TOLOWER "${BOTAN_SHA256}" BOTAN_SHA256)
string(LENGTH "${BOTAN_SHA256}" SHA256_LENGTH)
if(NOT SHA256_LENGTH EQUAL 64 OR NOT BOTAN_SHA256 MATCHES "^[0-9a-f]+$")
    message(FATAL_ERROR "-DBOTAN_SHA256=${BOTAN_SHA256} is not a SHA-256 value (64 hex digits).")
endif()

if(DEFINED WORK_DIR)
    regen_absolute_path(WORK_DIR)
else()
    set(WORK_DIR "${REPO_ROOT}/out/botan-regen")
endif()
regen_require_outside_third_party(WORK_DIR "${WORK_DIR}")
regen_require_own_work_dir("${WORK_DIR}")

if(DEFINED OUT_DIR)
    regen_absolute_path(OUT_DIR)
    regen_require_outside_third_party(OUT_DIR "${OUT_DIR}")
    regen_real_path(OUT_DIR_REAL "${OUT_DIR}")
    regen_real_path(REPO_ROOT_REAL "${REPO_ROOT}")
    if(OUT_DIR_REAL STREQUAL REPO_ROOT_REAL)
        message(FATAL_ERROR "-DOUT_DIR=${OUT_DIR} is the repository root. Choose another directory for the generated files.")
    endif()
endif()

if(DEFINED BOTAN_TARBALL)
    regen_absolute_path(BOTAN_TARBALL)
    if(NOT EXISTS "${BOTAN_TARBALL}" OR IS_DIRECTORY "${BOTAN_TARBALL}")
        message(FATAL_ERROR "-DBOTAN_TARBALL=${BOTAN_TARBALL}: no such file.")
    endif()
endif()

# Without -DPOLICY_FILE=, the pinned policy file is used, so that a plain run
# reproduces the committed files. -DPOLICY_FILE=none runs without one.
set(POLICY_SHA256 "none")
set(POLICY_FILE_ORIGIN "-DPOLICY_FILE=")
if(NOT DEFINED POLICY_FILE)
    if(DEFINED BOTAN_PINNED_POLICY_FILE AND NOT BOTAN_PINNED_POLICY_FILE STREQUAL "")
        set(POLICY_FILE "${REPO_ROOT}/${BOTAN_PINNED_POLICY_FILE}")
        set(POLICY_FILE_ORIGIN "BOTAN_PINNED_POLICY_FILE in third_party/botan/BotanPlatforms.cmake: ")
    endif()
elseif(POLICY_FILE STREQUAL "none")
    # A -D value of a script-mode run is a cache entry, so both are removed.
    unset(POLICY_FILE)
    unset(POLICY_FILE CACHE)
else()
    regen_absolute_path(POLICY_FILE)
endif()
if(DEFINED POLICY_FILE)
    if(NOT EXISTS "${POLICY_FILE}" OR IS_DIRECTORY "${POLICY_FILE}")
        message(FATAL_ERROR "${POLICY_FILE_ORIGIN}${POLICY_FILE}: no such file.")
    endif()
    file(SHA256 "${POLICY_FILE}" POLICY_SHA256)
endif()

# The enabled-module list, as configure.py gets it.
list(JOIN BOTAN_MODULES "," ENABLED_MODULES)
if(DEFINED EXTRA_MODULES)
    if(EXTRA_MODULES MATCHES "[ \t\r\n;]")
        message(FATAL_ERROR "-DEXTRA_MODULES=${EXTRA_MODULES}: give a comma-separated list without spaces.")
    endif()
    string(APPEND ENABLED_MODULES ",${EXTRA_MODULES}")
endif()
list(JOIN BOTAN_DISABLED_MODULES "," DISABLED_MODULES)
string(REPLACE "," ";" ENABLED_MODULE_LIST "${ENABLED_MODULES}")
foreach(MODULE IN LISTS BOTAN_FORBIDDEN_MODULES)
    if(MODULE IN_LIST ENABLED_MODULE_LIST)
        message(FATAL_ERROR "Module '${MODULE}' must never be enabled (see third_party/botan/BotanPlatforms.cmake).")
    endif()
endforeach()

# ================================
# Before any work: may we write?
# ================================

if(WRITE)
    regen_botan_tree_state(DIRTY_REASON)
    if(NOT DIRTY_REASON STREQUAL "")
        if(FORCE)
            message(STATUS "-DFORCE=ON: writing although ${DIRTY_REASON}")
        else()
            message(FATAL_ERROR
                "-DWRITE=ON refused: ${DIRTY_REASON}\n"
                "Nothing was generated or written. Commit or discard the changes first, "
                "or add -DFORCE=ON to overwrite anyway.")
        endif()
    endif()
endif()

# ================================
# Python
# ================================

if(DEFINED PYTHON)
    if(PYTHON MATCHES "[/\\\\]")
        set(PYTHON_EXE "${PYTHON}")
        regen_absolute_path(PYTHON_EXE)
    else()
        find_program(PYTHON_EXE NAMES "${PYTHON}" PATHS ENV PATH NO_DEFAULT_PATH NO_CACHE)
    endif()
    if(NOT PYTHON_EXE OR NOT EXISTS "${PYTHON_EXE}")
        message(FATAL_ERROR "-DPYTHON=${PYTHON}: no such interpreter.")
    endif()
else()
    find_program(PYTHON_EXE NAMES python3 PATHS ENV PATH NO_DEFAULT_PATH NO_CACHE)
    if(NOT PYTHON_EXE)
        message(FATAL_ERROR "No python3 on PATH. Give the interpreter with -DPYTHON=<path>.")
    endif()
endif()

execute_process(
    COMMAND "${PYTHON_EXE}" -I -c "import sys; print(sys.version)"
    RESULT_VARIABLE RC OUTPUT_VARIABLE PYTHON_VERSION ERROR_VARIABLE ERR
    OUTPUT_STRIP_TRAILING_WHITESPACE)
if(NOT RC STREQUAL "0")
    message(FATAL_ERROR
        "The Python interpreter does not run: ${PYTHON_EXE}\n"
        "  result: ${RC}\n  output: ${PYTHON_VERSION}${ERR}\n"
        "Give a working interpreter with -DPYTHON=<path>.")
endif()
string(REGEX REPLACE "[\r\n]+" " " PYTHON_VERSION "${PYTHON_VERSION}")

message(STATUS "Botan ${BOTAN_VERSION}, SHA-256 ${BOTAN_SHA256}")
message(STATUS "Python: ${PYTHON_EXE}")
message(STATUS "Python version: ${PYTHON_VERSION}")
message(STATUS "Work directory: ${WORK_DIR}")

# ================================
# Tarball: download or take the local one, then check the hash
# ================================

file(MAKE_DIRECTORY "${WORK_DIR}")
file(LOCK "${WORK_DIR}/regenerate.lock" GUARD PROCESS RESULT_VARIABLE LOCK_RESULT TIMEOUT 0)
if(NOT LOCK_RESULT STREQUAL "0")
    message(FATAL_ERROR "Another run is using ${WORK_DIR} (${LOCK_RESULT}). Wait for it, or give a different -DWORK_DIR=.")
endif()

if(DEFINED BOTAN_TARBALL)
    set(TARBALL "${BOTAN_TARBALL}")
    message(STATUS "Tarball: ${TARBALL} (local file)")
else()
    set(TARBALL "${WORK_DIR}/Botan-${BOTAN_VERSION}.tar.xz")
    set(CACHED_SHA256 "")
    if(EXISTS "${TARBALL}")
        file(SHA256 "${TARBALL}" CACHED_SHA256)
    endif()
    if(CACHED_SHA256 STREQUAL BOTAN_SHA256)
        message(STATUS "Tarball: ${TARBALL} (downloaded by an earlier run)")
    else()
        message(STATUS "Tarball: downloading ${BOTAN_URL}")
        file(DOWNLOAD "${BOTAN_URL}" "${TARBALL}"
            EXPECTED_HASH SHA256=${BOTAN_SHA256}
            TLS_VERIFY ON
            INACTIVITY_TIMEOUT 60
            STATUS DOWNLOAD_STATUS)
        list(GET DOWNLOAD_STATUS 0 DOWNLOAD_CODE)
        if(NOT DOWNLOAD_CODE STREQUAL "0")
            message(FATAL_ERROR "Download of ${BOTAN_URL} failed: ${DOWNLOAD_STATUS}")
        endif()
    endif()
endif()

file(SHA256 "${TARBALL}" TARBALL_SHA256)
if(NOT TARBALL_SHA256 STREQUAL BOTAN_SHA256)
    message(FATAL_ERROR
        "Tarball hash mismatch: ${TARBALL}\n"
        "  expected SHA-256: ${BOTAN_SHA256}\n"
        "  actual SHA-256:   ${TARBALL_SHA256}\n"
        "Nothing was extracted or generated.")
endif()
message(STATUS "Tarball SHA-256 verified")

# ================================
# Extract into a fresh directory (a tree from an earlier run is never reused)
# ================================

set(EXTRACT_DIR "${WORK_DIR}/src")
set(ROWS_DIR "${WORK_DIR}/rows")
file(REMOVE_RECURSE "${EXTRACT_DIR}" "${ROWS_DIR}")
file(GLOB OLD_LOGS "${WORK_DIR}/configure-*.log")
file(REMOVE ${OLD_LOGS} "${WORK_DIR}/MANIFEST")
file(MAKE_DIRECTORY "${EXTRACT_DIR}" "${ROWS_DIR}")
file(ARCHIVE_EXTRACT INPUT "${TARBALL}" DESTINATION "${EXTRACT_DIR}")

set(BOTAN_TREE "${EXTRACT_DIR}/Botan-${BOTAN_VERSION}")
set(CONFIGURE_PY "${BOTAN_TREE}/configure.py")
if(NOT EXISTS "${CONFIGURE_PY}")
    message(FATAL_ERROR "The tarball has no Botan-${BOTAN_VERSION}/configure.py (looked in ${EXTRACT_DIR}).")
endif()

# The module policy file is the only thing ever added to a Botan tree.
# No Botan source file is edited.
if(DEFINED POLICY_FILE)
    set(POLICY_DEST "${BOTAN_TREE}/src/build-data/policy/${BOTAN_POLICY_NAME}.txt")
    if(EXISTS "${POLICY_DEST}")
        message(FATAL_ERROR "Botan ${BOTAN_VERSION} already has a policy named '${BOTAN_POLICY_NAME}'; it is not overwritten.")
    endif()
    file(COPY_FILE "${POLICY_FILE}" "${POLICY_DEST}")
    message(STATUS "Policy file: ${POLICY_FILE} (SHA-256 ${POLICY_SHA256})")
endif()

# ================================
# One configure.py run per platform row
# ================================

string(REGEX REPLACE "^--system-cert-bundle=" "" ABSENT_CERT_BUNDLE "${BOTAN_SYSTEM_CERT_BUNDLE_ARG}")
set(EXPECTED_WARNING "WARNING: System cert bundle \"${ABSENT_CERT_BUNDLE}\" not found, ignoring")

set(PLATFORM_DIRS "")
set(GENERATED_FILES "")
set(GENERATED_SHA256S "")
set(MANIFEST_ROWS "")
foreach(ROW IN LISTS BOTAN_PLATFORM_TABLE)
    if(NOT ROW MATCHES "^([^|]+)\\|([^|]+)\\|([^|]+)\\|([^|]+)\\|([^|]+)\\|([^|]+)\\|([^|]*)$")
        message(FATAL_ERROR "Bad row in BOTAN_PLATFORM_TABLE: ${ROW}")
    endif()
    set(PLATFORM_DIR "${CMAKE_MATCH_1}")
    set(ROW_ARGS
        "--cc=${CMAKE_MATCH_2}"
        "--os=${CMAKE_MATCH_3}"
        "--cpu=${CMAKE_MATCH_4}"
        "--cc-min-version=${CMAKE_MATCH_5}"
        "--cc-bin=${CMAKE_MATCH_6}")
    string(REPLACE " " ";" ROW_EXTRA_ARGS "${CMAKE_MATCH_7}")
    list(APPEND PLATFORM_DIRS "${PLATFORM_DIR}")

    # The argument order is part of the output: configure.py records it.
    set(CONFIGURE_ARGS
        ${BOTAN_CONFIGURE_HEAD}
        ${ROW_ARGS}
        ${ROW_EXTRA_ARGS}
        "${BOTAN_SYSTEM_CERT_BUNDLE_ARG}"
        "--enable-modules=${ENABLED_MODULES}"
        "--disable-modules=${DISABLED_MODULES}")
    if(DEFINED POLICY_FILE)
        list(APPEND CONFIGURE_ARGS "--module-policy=${BOTAN_POLICY_NAME}")
    endif()
    list(JOIN CONFIGURE_ARGS " " CONFIGURE_LINE)
    set(CONFIGURE_LINE "configure.py ${CONFIGURE_LINE}")
    string(APPEND MANIFEST_ROWS "\n[${PLATFORM_DIR}]\nconfigure: ${CONFIGURE_LINE}\n")

    # Each row has its own working directory; configure.py writes botan_all.h,
    # botan_all.cpp and its build directory there. No shell is involved, so
    # "aes*" reaches configure.py as it is.
    set(ROW_DIR "${ROWS_DIR}/${PLATFORM_DIR}")
    file(MAKE_DIRECTORY "${ROW_DIR}")
    execute_process(
        COMMAND "${PYTHON_EXE}" -I -B "${CONFIGURE_PY}" ${CONFIGURE_ARGS}
        WORKING_DIRECTORY "${ROW_DIR}"
        RESULT_VARIABLE RC
        OUTPUT_VARIABLE CONFIGURE_LOG
        ERROR_VARIABLE CONFIGURE_LOG)
    string(REPLACE "\r" "" CONFIGURE_LOG "${CONFIGURE_LOG}")
    set(LOG_FILE "${WORK_DIR}/configure-${PLATFORM_DIR}.log")
    file(WRITE "${LOG_FILE}" "${CONFIGURE_LINE}\n\n${CONFIGURE_LOG}")
    if(NOT RC STREQUAL "0")
        message(FATAL_ERROR "${PLATFORM_DIR}: configure.py failed (${RC}). Log: ${LOG_FILE}\n${CONFIGURE_LOG}")
    endif()

    regen_scan_log(CONFIGURE_LOG "${PLATFORM_DIR}" "${EXPECTED_WARNING}" LOADED_MODULES EXPECTED_WARNING_SEEN)
    if(NOT EXPECTED_WARNING_SEEN)
        message(FATAL_ERROR
            "${PLATFORM_DIR}: configure.py did not report the absent certificate bundle "
            "(${ABSENT_CERT_BUNDLE}). The output would depend on this machine. Log: ${LOG_FILE}")
    endif()
    if(LOADED_MODULES STREQUAL "")
        message(FATAL_ERROR "${PLATFORM_DIR}: no 'Loading modules' line in configure.py's output. Log: ${LOG_FILE}")
    endif()
    string(REPLACE " " ";" LOADED_MODULE_LIST "${LOADED_MODULES}")
    foreach(MODULE IN LISTS BOTAN_FORBIDDEN_MODULES)
        if(MODULE IN_LIST LOADED_MODULE_LIST)
            message(FATAL_ERROR "${PLATFORM_DIR}: module '${MODULE}' was loaded; it must never be (see third_party/botan/BotanPlatforms.cmake). Log: ${LOG_FILE}")
        endif()
    endforeach()

    foreach(FILE_NAME IN LISTS AMALGAMATION_FILES)
        if(NOT EXISTS "${ROW_DIR}/${FILE_NAME}")
            message(FATAL_ERROR "${PLATFORM_DIR}: configure.py did not write ${FILE_NAME}. Log: ${LOG_FILE}")
        endif()
        file(SHA256 "${ROW_DIR}/${FILE_NAME}" FILE_SHA256)
        list(APPEND GENERATED_FILES "${PLATFORM_DIR}/${FILE_NAME}")
        list(APPEND GENERATED_SHA256S "${FILE_SHA256}")
        string(APPEND MANIFEST_ROWS "${FILE_SHA256}  ${PLATFORM_DIR}/${FILE_NAME}\n")
    endforeach()

    # MANIFEST records the configure line; it must be the one in the file.
    file(STRINGS "${ROW_DIR}/botan_all.cpp" RECORDED_LINE REGEX "^\\* 'configure\\.py " LIMIT_COUNT 1)
    if(NOT RECORDED_LINE STREQUAL "* '${CONFIGURE_LINE}'")
        message(FATAL_ERROR
            "${PLATFORM_DIR}: botan_all.cpp does not record the configure line that was run.\n"
            "  run:      ${CONFIGURE_LINE}\n  recorded: ${RECORDED_LINE}")
    endif()

    list(LENGTH LOADED_MODULE_LIST LOADED_COUNT)
    message(STATUS "${PLATFORM_DIR}: generated (${LOADED_COUNT} modules)")
endforeach()

# ================================
# MANIFEST: the same bytes on every machine (no date, host or Python version)
# ================================

string(CONCAT MANIFEST_TEXT
    "# Botan amalgamation manifest for NoisePQC++.\n"
    "# Written by ${GENERATOR_PATH}. Do not edit by hand.\n"
    "botan-version: ${BOTAN_VERSION}\n"
    "tarball-url: ${BOTAN_URL}\n"
    "tarball-sha256: ${BOTAN_SHA256}\n"
    "policy-file-sha256: ${POLICY_SHA256}\n"
    "generator: ${GENERATOR_PATH}\n"
    "${MANIFEST_ROWS}")
if(MANIFEST_TEXT MATCHES "@")
    message(FATAL_ERROR "MANIFEST text contains '@', which file(CONFIGURE) would treat as a variable reference.")
endif()
# file(CONFIGURE ... NEWLINE_STYLE LF) writes LF on every host; file(WRITE)
# would write CRLF on Windows.
set(GENERATED_MANIFEST "${WORK_DIR}/MANIFEST")
file(CONFIGURE OUTPUT "${GENERATED_MANIFEST}" CONTENT "${MANIFEST_TEXT}" @ONLY NEWLINE_STYLE LF)
file(SHA256 "${GENERATED_MANIFEST}" MANIFEST_SHA256)
message(STATUS "MANIFEST SHA-256: ${MANIFEST_SHA256}")

# ================================
# OUT_DIR: keep a copy of the generated files
# ================================

if(DEFINED OUT_DIR)
    foreach(PLATFORM_DIR IN LISTS PLATFORM_DIRS)
        file(MAKE_DIRECTORY "${OUT_DIR}/${PLATFORM_DIR}")
    endforeach()
    foreach(GENERATED_FILE IN LISTS GENERATED_FILES)
        file(COPY_FILE "${ROWS_DIR}/${GENERATED_FILE}" "${OUT_DIR}/${GENERATED_FILE}")
    endforeach()
    file(COPY_FILE "${GENERATED_MANIFEST}" "${OUT_DIR}/MANIFEST")
    message(STATUS "Generated files kept in ${OUT_DIR}")
endif()

# ================================
# Compare with the committed files; write them only with -DWRITE=ON
# ================================

list(LENGTH GENERATED_FILES FILE_COUNT)
set(MATCH_COUNT 0)
foreach(GENERATED_FILE GENERATED_SHA256 IN ZIP_LISTS GENERATED_FILES GENERATED_SHA256S)
    set(COMMITTED_FILE "${BOTAN_DIR}/${GENERATED_FILE}")
    set(COMMITTED_SHA256 "")
    if(EXISTS "${COMMITTED_FILE}")
        file(SHA256 "${COMMITTED_FILE}" COMMITTED_SHA256)
    endif()
    if(COMMITTED_SHA256 STREQUAL GENERATED_SHA256)
        math(EXPR MATCH_COUNT "${MATCH_COUNT} + 1")
        message(STATUS "${GENERATED_FILE}: matches")
    elseif(COMMITTED_SHA256 STREQUAL "")
        message(STATUS "${GENERATED_FILE}: differs (no committed file)")
    else()
        message(STATUS "${GENERATED_FILE}: differs")
    endif()
endforeach()

# A committed MANIFEST must match too. Before the first -DWRITE=ON run there is none.
set(COMMITTED_MANIFEST "${BOTAN_DIR}/MANIFEST")
set(MANIFEST_DIFFERS FALSE)
if(EXISTS "${COMMITTED_MANIFEST}")
    file(SHA256 "${COMMITTED_MANIFEST}" COMMITTED_SHA256)
    if(COMMITTED_SHA256 STREQUAL MANIFEST_SHA256)
        message(STATUS "MANIFEST: matches")
    else()
        set(MANIFEST_DIFFERS TRUE)
        message(STATUS "MANIFEST: differs")
    endif()
else()
    message(STATUS "MANIFEST: none in third_party/botan/")
endif()

if(WRITE)
    foreach(PLATFORM_DIR IN LISTS PLATFORM_DIRS)
        file(MAKE_DIRECTORY "${BOTAN_DIR}/${PLATFORM_DIR}")
    endforeach()
    foreach(GENERATED_FILE IN LISTS GENERATED_FILES)
        file(COPY_FILE "${ROWS_DIR}/${GENERATED_FILE}" "${BOTAN_DIR}/${GENERATED_FILE}")
    endforeach()
    file(COPY_FILE "${GENERATED_MANIFEST}" "${COMMITTED_MANIFEST}")
    math(EXPR CHANGED_COUNT "${FILE_COUNT} - ${MATCH_COUNT}")
    message(STATUS "WRITTEN: ${FILE_COUNT} files and MANIFEST in ${BOTAN_DIR} (${CHANGED_COUNT} of ${FILE_COUNT} files changed)")
elseif(MATCH_COUNT EQUAL FILE_COUNT AND NOT MANIFEST_DIFFERS)
    message(STATUS "VERIFIED: all ${FILE_COUNT} generated files match the committed ones. Nothing was written.")
else()
    message(STATUS "DIFFERENT: ${MATCH_COUNT} of ${FILE_COUNT} generated files match the committed ones. Nothing was written (exit code 3).")
    cmake_language(EXIT 3)
endif()
