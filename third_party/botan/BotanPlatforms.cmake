# ================================
# Botan amalgamation: pinned release and platform table
# ================================
# MAINTAINER DATA. Nothing in the NoisePQC++ build includes this file. It is
# read only by third_party/botan/RegenerateBotan.cmake, the maintainer-only
# script that regenerates third_party/botan/plat_*/botan_all.{h,cpp}.
#
# One row per third_party/botan/plat_* directory. Every value here ends up in
# the generated files (Botan's configure.py records its command line in
# botan_all.cpp), so a change to this file changes the amalgamations.

# The pinned Botan release.
set(BOTAN_PINNED_VERSION "3.14.1")
set(BOTAN_PINNED_URL "https://botan.randombit.net/releases/Botan-3.14.1.tar.xz")
set(BOTAN_PINNED_SHA256 "5b85cba0f014d344eb8e9919aee0a3bdc31e16acb05816410025be9bee1e0930")

# URL of any other release (used when -DBOTAN_VERSION= overrides the pin).
# @BOTAN_VERSION@ is replaced by the version.
set(BOTAN_URL_TEMPLATE "https://botan.randombit.net/releases/Botan-@BOTAN_VERSION@.tar.xz")

# Modules, in the order they are passed to --enable-modules.
# Never add thread_utils: it would move hashing onto a thread pool inside the
# process. RegenerateBotan.cmake refuses to generate with it.
#
# os_utils is last. Botan's CPU feature detection on Linux arm64 (getauxval)
# is compiled only with this module; without it Botan detects no feature
# there and runs ChaCha20 without NEON, and AES, GHASH and SHA-2 without the
# ARMv8 instructions. macOS and x86 detection do not need it.
set(BOTAN_MODULES
    ml_kem
    x25519
    x448
    chacha20poly1305
    "aes*"
    gcm
    "ghash*"
    "chacha*"
    "poly1305*"
    "sha2_32*"
    "sha2_64*"
    blake2
    blake2s
    system_rng
    hex
    hkdf
    os_utils)

# Modules passed to --disable-modules.
set(BOTAN_DISABLED_MODULES chacha_rng)

# Modules that must never be loaded, whether named or pulled in as a dependency.
set(BOTAN_FORBIDDEN_MODULES thread_utils)

# The platform table. Fields, separated by "|":
#   dir | --cc | --os | --cpu | --cc-min-version | --cc-bin | extra arguments
#
# --cc-bin is a fixed label, not a path: with --disable-cc-tests and an
# explicit --cc-min-version, configure.py never runs the compiler.
# The Windows row needs --prefix: on a macOS or Linux host configure.py
# rejects the Windows default prefix (c:\Botan). --libdir states the lib
# directory explicitly. Both values are unused by NoisePQC++.
set(BOTAN_PLATFORM_TABLE
    "plat_mac_arm64|clang|macos|arm64|21.0|clang++|"
    "plat_linux_arm64|clang|linux|aarch64|21.0|clang++|"
    "plat_linux_x86_clang|clang|linux|x86_64|21.0|clang++|"
    "plat_linux_x86_gcc|gcc|linux|x86_64|15.2|g++|"
    "plat_win_x86|msvc|windows|x86_64|19.44|cl|--prefix=/botan --libdir=/botan/lib")

# Arguments before the per-row ones. The order is part of the output.
# The build dir is a fixed relative name: each row runs in its own working
# directory, and an absolute path would be recorded and change every run.
set(BOTAN_CONFIGURE_HEAD
    --with-build-dir=build-minimal-amalg
    --minimized-build
    --amalgamation
    --disable-cc-tests
    --disable-deprecated-features
    --disable-shared-library)

# Without --system-cert-bundle, configure.py looks for a CA bundle on the
# generating machine and records whatever it finds. This path exists nowhere,
# so BOTAN_SYSTEM_CERT_BUNDLE stays undefined on every row and every host.
set(BOTAN_SYSTEM_CERT_BUNDLE_ARG "--system-cert-bundle=/noisepqc/no-system-cert-bundle")

# Name of the module policy that RegenerateBotan.cmake installs into the
# extracted Botan tree (src/build-data/policy/<name>.txt) and selects with
# --module-policy.
set(BOTAN_POLICY_NAME "noisepqc")

# The pinned module policy file, relative to the repository root. It is used
# unless -DPOLICY_FILE= names another one (or "none").
#
# --minimized-build loads only the modules named above and what they depend
# on. A normal Botan build also loads kyber_avx2 (ML-KEM with AVX2) and the
# Keccak hash engines by itself; this policy lists them as "if available", so
# they are loaded on the platforms that have them. Without it, ML-KEM on x86
# is slower than in a stock Botan build.
set(BOTAN_PINNED_POLICY_FILE "third_party/botan/botan-policy-noisepqc.txt")
