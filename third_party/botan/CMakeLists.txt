# ================================
# Botan Static Library Configuration
# ================================

# Verify PLATFORM_DIR is set by parent
if(NOT DEFINED PLATFORM_DIR)
    message(FATAL_ERROR "PLATFORM_DIR must be set before configuring Botan")
endif()

# Define the path to the platform-specific source directory
set(PLATFORM_SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/${PLATFORM_DIR})

# Verify the platform directory exists
if(NOT EXISTS ${PLATFORM_SRC_DIR})
    message(FATAL_ERROR "Platform directory not found: ${PLATFORM_SRC_DIR}")
endif()

# ================================
# Integrity check against MANIFEST
# ================================
# third_party/botan/MANIFEST records the SHA-256 of every generated
# amalgamation file (it is written by third_party/botan/RegenerateBotan.cmake). The two
# files of the selected platform must be the recorded ones. Needs neither
# Python nor network access.
option(NOISEPQC_BOTAN_SKIP_INTEGRITY
    "Build the Botan amalgamation without checking it against third_party/botan/MANIFEST" OFF)

set(BOTAN_MANIFEST "${CMAKE_CURRENT_SOURCE_DIR}/MANIFEST")
set(BOTAN_INTEGRITY_ADVICE
    "The Botan amalgamation in third_party/botan/ must be the one recorded in "
    "third_party/botan/MANIFEST. Restore the files (in a git checkout: "
    "'git checkout -- third_party/botan'), and check that no tool converted "
    "their line endings. To build with unverified Botan sources anyway, "
    "configure with -DNOISEPQC_BOTAN_SKIP_INTEGRITY=ON.")
list(JOIN BOTAN_INTEGRITY_ADVICE "" BOTAN_INTEGRITY_ADVICE)

if(NOISEPQC_BOTAN_SKIP_INTEGRITY)
    message(WARNING
        "NOISEPQC_BOTAN_SKIP_INTEGRITY=ON: the Botan sources in "
        "third_party/botan/${PLATFORM_DIR}/ are UNVERIFIED. They were not "
        "checked against third_party/botan/MANIFEST.")
elseif(NOT EXISTS "${BOTAN_MANIFEST}")
    message(FATAL_ERROR
        "Botan integrity check failed: ${BOTAN_MANIFEST} is missing.\n"
        "${BOTAN_INTEGRITY_ADVICE}")
else()
    # The lines "<sha256>  <platform dir>/botan_all.{h,cpp}" of this platform.
    file(STRINGS "${BOTAN_MANIFEST}" BOTAN_MANIFEST_LINES
        REGEX "^[0-9a-f]+  ${PLATFORM_DIR}/botan_all\\.(h|cpp)$")
    foreach(BOTAN_FILE_NAME IN ITEMS botan_all.h botan_all.cpp)
        set(BOTAN_FILE "${PLATFORM_SRC_DIR}/${BOTAN_FILE_NAME}")
        set(EXPECTED_SHA256 "")
        foreach(MANIFEST_LINE IN LISTS BOTAN_MANIFEST_LINES)
            if(MANIFEST_LINE MATCHES "^([0-9a-f]+)  (.+)$"
                    AND CMAKE_MATCH_2 STREQUAL "${PLATFORM_DIR}/${BOTAN_FILE_NAME}")
                set(EXPECTED_SHA256 "${CMAKE_MATCH_1}")
            endif()
        endforeach()
        string(LENGTH "${EXPECTED_SHA256}" EXPECTED_SHA256_LENGTH)
        if(NOT EXISTS "${BOTAN_FILE}")
            set(ACTUAL_SHA256 "(the file is missing)")
        else()
            file(SHA256 "${BOTAN_FILE}" ACTUAL_SHA256)
        endif()
        if(NOT EXPECTED_SHA256_LENGTH EQUAL 64)
            message(FATAL_ERROR
                "Botan integrity check failed: ${BOTAN_FILE}\n"
                "  ${BOTAN_MANIFEST} has no SHA-256 line for ${PLATFORM_DIR}/${BOTAN_FILE_NAME}\n"
                "  expected SHA-256 (MANIFEST): (none)\n"
                "  actual SHA-256:              ${ACTUAL_SHA256}\n"
                "${BOTAN_INTEGRITY_ADVICE}")
        elseif(NOT ACTUAL_SHA256 STREQUAL EXPECTED_SHA256)
            message(FATAL_ERROR
                "Botan integrity check failed: ${BOTAN_FILE}\n"
                "  expected SHA-256 (MANIFEST): ${EXPECTED_SHA256}\n"
                "  actual SHA-256:              ${ACTUAL_SHA256}\n"
                "${BOTAN_INTEGRITY_ADVICE}")
        endif()
    endforeach()
endif()

# One status line: the Botan version and the MANIFEST that describe these
# sources, and whether git sees the amalgamations or MANIFEST as changed.
set(BOTAN_VERSION_TEXT "version unknown")
set(BOTAN_MANIFEST_TEXT "no MANIFEST")
if(EXISTS "${BOTAN_MANIFEST}")
    file(STRINGS "${BOTAN_MANIFEST}" BOTAN_VERSION_LINE REGEX "^botan-version: " LIMIT_COUNT 1)
    if(BOTAN_VERSION_LINE MATCHES "^botan-version: *([0-9A-Za-z.+-]+)$")
        set(BOTAN_VERSION_TEXT "${CMAKE_MATCH_1}")
    endif()
    file(SHA256 "${BOTAN_MANIFEST}" BOTAN_MANIFEST_SHA256)
    string(SUBSTRING "${BOTAN_MANIFEST_SHA256}" 0 12 BOTAN_MANIFEST_SHA256)
    set(BOTAN_MANIFEST_TEXT "MANIFEST sha256 ${BOTAN_MANIFEST_SHA256}")
endif()

# "unmodified" and "modified locally" need a git checkout that tracks these
# files; an exported tree, or one unpacked inside another repository, gives
# "git state unknown".
set(BOTAN_GIT_STATE "git state unknown")
find_package(Git QUIET)
if(Git_FOUND)
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" -C "${CMAKE_CURRENT_SOURCE_DIR}"
            ls-files --error-unmatch -- "${PLATFORM_DIR}/botan_all.cpp"
        RESULT_VARIABLE GIT_RESULT OUTPUT_QUIET ERROR_QUIET)
    if(GIT_RESULT STREQUAL "0")
        execute_process(
            COMMAND "${GIT_EXECUTABLE}" -C "${CMAKE_CURRENT_SOURCE_DIR}" diff --quiet HEAD -- "plat_*" MANIFEST
            RESULT_VARIABLE GIT_RESULT OUTPUT_QUIET ERROR_QUIET)
        if(GIT_RESULT STREQUAL "0")
            set(BOTAN_GIT_STATE "unmodified")
        elseif(GIT_RESULT STREQUAL "1")
            set(BOTAN_GIT_STATE "modified locally")
        endif()
    endif()
endif()
if(NOISEPQC_BOTAN_SKIP_INTEGRITY)
    string(APPEND BOTAN_GIT_STATE ", integrity check skipped")
endif()
message(STATUS "NoisePQC++: Botan ${BOTAN_VERSION_TEXT} amalgamation (${BOTAN_MANIFEST_TEXT}), ${BOTAN_GIT_STATE}")

# Add the static library target
add_library(botan_static STATIC
    ${PLATFORM_SRC_DIR}/botan_all.cpp
)

# Set its include directory as PUBLIC
target_include_directories(botan_static
    PUBLIC
    ${PLATFORM_SRC_DIR}
)

message(STATUS "Configured Botan static library from: ${PLATFORM_DIR}")

# ================================
# Botan compile options
# ================================
# Botan is performance-critical third-party code: always optimized,
# independent of the project build type. There is never a reason to debug
# Botan internals at -O0, and NOISE_DEBUG_BUILD logging builds must still
# measure realistic crypto costs.
if(MSVC)
    # /O2 is incompatible with the /RTC1 CMake adds to MSVC Debug configs,
    # so MSVC Debug keeps default /Od (accepted platform limitation).
    target_compile_options(botan_static PRIVATE
        $<$<NOT:$<CONFIG:Debug>>:/O2>
        ${NOISE_BOTAN_ARCH_FLAGS} /Gy /w)
else()
    # -O3 appended after any config default; last optimization flag wins.
    target_compile_options(botan_static PRIVATE
        -O3 ${NOISE_BOTAN_ARCH_FLAGS} -ffunction-sections -fdata-sections -w)
endif()
target_compile_definitions(botan_static PRIVATE NDEBUG)

# Link-time optimization in Release configs (cmake/BuildConfig.cmake)
noisepqc_optimize_target(botan_static)
