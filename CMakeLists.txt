cmake_minimum_required(VERSION 3.14)
project(term-ime VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS} -Wall -Wextra")
# Release: optimize for size + dead-code elimination + link-time optimization.
# -Os + -ffunction-sections/-fdata-sections + --gc-sections drops the fully-static
# binary from ~8.1M to ~6.1M (FTXUI/librime unused modules discarded); -flto then
# removes cross-TU unreferenced template instantiations (esp. std::regex) for
# ~6.1M -> 4.2M once the release binary is stripped (see STRIP_RELEASE below).
# Function/data sections + gc-sections are
# also added to the final link for the term-ime executable below.
set(CMAKE_CXX_FLAGS_RELEASE "-Os -ffunction-sections -fdata-sections -flto")
set(CMAKE_C_FLAGS_RELEASE "-Os -ffunction-sections -fdata-sections -flto")
set(CMAKE_EXE_LINKER_FLAGS_RELEASE "-Wl,--gc-sections -flto")

# ============================================================
# Sanitizers (product-grade hardening / leak detection)
# ============================================================
option(ENABLE_ASAN "Enable AddressSanitizer + LeakSanitizer" OFF)
option(ENABLE_UBSAN "Enable UndefinedBehaviorSanitizer" OFF)
if(ENABLE_ASAN)
    message(STATUS "Enabling AddressSanitizer + LeakSanitizer")
    add_compile_options(-fsanitize=address -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=address)
endif()
if(ENABLE_UBSAN)
    message(STATUS "Enabling UndefinedBehaviorSanitizer")
    # vptr is off: the vendored leveldb archive is built without the RTTI the
    # check needs, so librime's level_db.cc.o ends up referencing
    # `typeinfo for leveldb::DB` and the test binaries fail to link.
    add_compile_options(-fsanitize=undefined -fno-sanitize=vptr -fno-omit-frame-pointer -g)
    add_link_options(-fsanitize=undefined -fno-sanitize=vptr)
endif()

# ============================================================
# Dependencies
# ============================================================
# The install tree is the application, not a development SDK: the vendored
# UI/test libraries must not drop their headers, archives and pkg-config files
# next to our binary. spdlog and json already default to no-install as
# subprojects; ftxui and googletest default to install, so turn them off.
set(FTXUI_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
add_subdirectory(deps/ftxui)
add_subdirectory(deps/spdlog)
add_subdirectory(deps/json)
add_subdirectory(deps/googletest)

# Build librime from source (minimal configuration). Self-contained build
# (no system librime-dev dependency) for reproducibility across distros.

# ----------------------------------------------------------------
# librime's transitive deps — build vendored sources as STATIC archives
# ----------------------------------------------------------------
# librime's find modules (deps/librime/cmake/Find*.cmake) use find_library/
# find_path, so they resolve to installed files, not add_subdirectory targets.
# We mirror librime's own deps.mk: configure+build+install each vendored dep
# (yaml-cpp, leveldb, marisa, opencc) into a private stage prefix, then put it
# on CMAKE_PREFIX_PATH so librime's find_package picks up the static .a + headers
# instead of system .so. BUILD_STATIC=ON (set below) flips every *_STATIC flag
# so the find modules prefer .a and define the correct static guards.
#
# leveldb builds WITHOUT snappy (check_library_exists finds none in our static
# stage -> HAVE_SNAPPY stays OFF), eliminating the snappy runtime dep.
# opencc builds with its own bundled marisa (USE_SYSTEM_MARISA=OFF) but does not
# embed it (libopencc.a has no marisa:: symbols), so librime's own marisa link
# satisfies it — no duplicate.
set(_RIME_DEPS_STAGE ${CMAKE_BINARY_DIR}/_deps_stage)
set(_RIME_DEPS
    ${CMAKE_SOURCE_DIR}/deps/librime/deps/yaml-cpp
    ${CMAKE_SOURCE_DIR}/deps/librime/deps/leveldb
    ${CMAKE_SOURCE_DIR}/deps/librime/deps/marisa-trie
    ${CMAKE_SOURCE_DIR}/deps/librime/deps/opencc)
set(_RIME_DEPS_STAMP ${_RIME_DEPS_STAGE}/.installed)
if(NOT EXISTS ${_RIME_DEPS_STAMP})
    message(STATUS "Building vendored librime deps (yaml-cpp/leveldb/marisa/opencc) -> ${_RIME_DEPS_STAGE}")
    file(MAKE_DIRECTORY ${_RIME_DEPS_STAGE})
    set(_DEP_COMMON -DBUILD_SHARED_LIBS=OFF -DCMAKE_BUILD_TYPE=Release
                    -DCMAKE_INSTALL_PREFIX=${_RIME_DEPS_STAGE}
                    -DCMAKE_POSITION_INDEPENDENT_CODE=ON)
    # These four are configured as SEPARATE cmake projects, so they do NOT
    # inherit our toolchain settings. Forward them so the archives match the
    # binary we link.
    if(CMAKE_TOOLCHAIN_FILE)
        list(APPEND _DEP_COMMON -DCMAKE_TOOLCHAIN_FILE=${CMAKE_TOOLCHAIN_FILE})
    endif()
    # yaml-cpp
    execute_process(COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR}/deps/librime/deps/yaml-cpp
                            -B ${CMAKE_BINARY_DIR}/_deps_build/yaml-cpp
                            ${_DEP_COMMON} -DYAML_CPP_BUILD_TESTS=OFF -DYAML_CPP_BUILD_TOOLS=OFF
                            -DYAML_CPP_BUILD_CONTRIB=OFF -DYAML_CPP_INSTALL=ON RESULT_VARIABLE _rc)
    if(_rc EQUAL 0)
        execute_process(COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR}/_deps_build/yaml-cpp
                                --target install -j RESULT_VARIABLE _rc)
    endif()
    # leveldb (no snappy in this static env)
    if(_rc EQUAL 0)
        execute_process(COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR}/deps/librime/deps/leveldb
                                -B ${CMAKE_BINARY_DIR}/_deps_build/leveldb
                                ${_DEP_COMMON} -DLEVELDB_BUILD_TESTS=OFF -DLEVELDB_BUILD_BENCHMARKS=OFF
                                RESULT_VARIABLE _rc)
    endif()
    if(_rc EQUAL 0)
        execute_process(COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR}/_deps_build/leveldb
                                --target install -j RESULT_VARIABLE _rc)
    endif()
    # marisa-trie
    if(_rc EQUAL 0)
        execute_process(COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR}/deps/librime/deps/marisa-trie
                                -B ${CMAKE_BINARY_DIR}/_deps_build/marisa ${_DEP_COMMON} RESULT_VARIABLE _rc)
    endif()
    if(_rc EQUAL 0)
        execute_process(COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR}/_deps_build/marisa
                                --target install -j RESULT_VARIABLE _rc)
    endif()
    # opencc (bundled marisa, but not embedded). Its dictionaries are NOT built
    # here: generating them needs a host Python plus a host-built opencc_dict that
    # gets executed at build time, which a cross build cannot run. librime reads
    # opencc data from the bundled rime-data (deps/librime/dict/opencc/), never
    # from opencc's install prefix, so the engine only links libopencc.
    if(_rc EQUAL 0)
        execute_process(COMMAND ${CMAKE_COMMAND} -S ${CMAKE_SOURCE_DIR}/deps/librime/deps/opencc
                                -B ${CMAKE_BINARY_DIR}/_deps_build/opencc
                                ${_DEP_COMMON} -DUSE_SYSTEM_MARISA=OFF -DBUILD_TESTING=OFF
                                -DOPENCC_BUILD_DATA=OFF -DOPENCC_BUILD_TOOLS=OFF
                                RESULT_VARIABLE _rc)
    endif()
    if(_rc EQUAL 0)
        execute_process(COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR}/_deps_build/opencc
                                --target install -j RESULT_VARIABLE _rc)
    endif()
    if(NOT _rc EQUAL 0)
        message(FATAL_ERROR "Failed to build a vendored librime dep (rc=${_rc}). See ${CMAKE_BINARY_DIR}/_deps_build/.")
    endif()
    file(WRITE ${_RIME_DEPS_STAMP} "done\n")
endif()
list(PREPEND CMAKE_PREFIX_PATH ${_RIME_DEPS_STAGE})

# The NDK toolchain sets CMAKE_FIND_ROOT_PATH_MODE_{LIBRARY,INCLUDE} to ONLY,
# which confines find_library/find_path to the NDK sysroot. Our vendored deps
# were just built into _deps_stage (a build-tree path, not a sysroot path), so
# librime's find modules cannot see libyaml-cpp.a & co. and configure dies with
# Boost: only the HEADER-ONLY libs are used (signals2, unordered_map/set,
# algorithm/string, crc) — librime was patched to use std::regex instead of
# boost::regex, so no compiled boost_regex/filesystem/system lib is needed and
# there is no ICU. find_package(Boost) (no COMPONENTS) pulls just the headers;
# Boost::regex/filesystem/system are NOT linked. (System Boost headers are a
# build-time-only dep; they compile into our binary — zero runtime Boost dep.)

set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(BUILD_TEST OFF CACHE BOOL "" FORCE)
set(BUILD_DATA OFF CACHE BOOL "" FORCE)
set(BUILD_SAMPLE OFF CACHE BOOL "" FORCE)
set(ENABLE_LOGGING OFF CACHE BOOL "" FORCE)
set(ENABLE_THREADING ON CACHE BOOL "" FORCE)
set(ENABLE_TIMESTAMP OFF CACHE BOOL "" FORCE)
# BUILD_STATIC makes librime's find modules prefer .a (via *_STATIC) and set the
# static-define guards (YAML_CPP_STATIC_DEFINE, Opencc_BUILT_AS_STATIC, etc.).
set(BUILD_STATIC ON CACHE BOOL "" FORCE)
add_subdirectory(deps/librime EXCLUDE_FROM_ALL)

# ----------------------------------------------------------------
# libuv (bundled submodule, no system package)
# ----------------------------------------------------------------
set(LIBUV_BUILD_SHARED OFF CACHE BOOL "" FORCE)
add_subdirectory(deps/libuv EXCLUDE_FROM_ALL)
# libuv defines `uv_a` (static) which propagates its own include dirs.
set(LIBUV_TARGET uv_a)
message(STATUS "Using bundled libuv (target: uv_a)")

# SML (State Machine Library) - header-only
set(SML_INCLUDE_DIR ${CMAKE_SOURCE_DIR}/deps/sml/include)

# utf8proc - UTF-8 processing library
add_library(utf8proc STATIC
    deps/utf8proc/utf8proc.c
)
target_include_directories(utf8proc PUBLIC ${CMAKE_SOURCE_DIR}/deps/utf8proc)
target_compile_definitions(utf8proc PRIVATE UTF8PROC_STATIC)

# ============================================================
# IME Library (independent, reusable)
# ============================================================
add_library(term-ime-lib STATIC
    src/ime/engine.cpp
    src/ime/rime_engine.cpp
    src/ime/rime_data.cpp
    src/ime/language.cpp
    src/util/utf8.cpp
    src/util/i18n.cpp
)

target_include_directories(term-ime-lib
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_SOURCE_DIR}/src>
        $<INSTALL_INTERFACE:include>
        ${CMAKE_SOURCE_DIR}/deps/librime/include
        ${CMAKE_SOURCE_DIR}/deps/librime/src
)

target_link_libraries(term-ime-lib
    PUBLIC rime-static
    PUBLIC nlohmann_json::nlohmann_json
    PUBLIC spdlog::spdlog
    PUBLIC utf8proc
)
# Boost: fully removed. librime's boost::algorithm/signals2/interprocess/crc/uuid
# are replaced by <rime/*.hpp> shims (std::regex replaced boost::regex earlier);
# the only remaining <boost/...> include is boost/sml.hpp, provided by the
# bundled deps/sml submodule (SML_INCLUDE_DIR), not by system Boost. No
# find_package(Boost), no libboost-all-dev build dep.

set_target_properties(term-ime-lib PROPERTIES
    OUTPUT_NAME "termime"
    VERSION ${PROJECT_VERSION}
    SOVERSION 1
)

# ============================================================
# Terminal Library
# ============================================================
add_library(term-terminal STATIC
    src/terminal/pty.cpp
    src/terminal/screen.cpp
    src/terminal/parser.cpp
    src/terminal/child_output_filter.cpp
    src/ui/renderer.cpp
    src/ui/jsx.cpp
    src/ui/components.cpp
    src/ui/settings.cpp
)

target_include_directories(term-terminal
    PUBLIC ${CMAKE_SOURCE_DIR}/src
)

target_link_libraries(term-terminal
    PUBLIC term-ime-lib
    PRIVATE spdlog::spdlog
    PRIVATE nlohmann_json::nlohmann_json
    PRIVATE ftxui::dom
    PRIVATE ftxui::screen
)

# forkpty() lives in libutil on glibc.
target_link_libraries(term-terminal PRIVATE util)

# ============================================================
# Core Event System
# ============================================================
add_library(term-core STATIC
    src/core/event_loop.cpp
    src/core/app.cpp
    src/core/config.cpp
    src/core/input_processor.cpp
)

target_include_directories(term-core
    PUBLIC ${CMAKE_SOURCE_DIR}/src
    PUBLIC ${SML_INCLUDE_DIR}
)

target_link_libraries(term-core
    PUBLIC term-terminal
    PUBLIC term-ime-lib
    PUBLIC ${LIBUV_TARGET}
    PRIVATE ftxui::dom
    PRIVATE ftxui::screen
)

# ============================================================
# Main Executable
# ============================================================
add_executable(term-ime src/main.cpp)

target_link_libraries(term-ime
    PRIVATE term-core
    PRIVATE term-terminal
    PRIVATE term-ime-lib
    PRIVATE spdlog::spdlog
    PRIVATE ftxui::dom
    PRIVATE ftxui::screen
)
# Fully static single-file executable: link glibc/libstdc++/libgcc statically too,
# so the binary has zero runtime shared-library deps (only the dynamic loader).
# forkpty (libutil) is part of static glibc, so -lutil resolves to libutil.a.
# Sanitizers bring their own runtime and cannot be linked into a fully static
# executable ("cannot specify -static with -fsanitize=address"), so the
# instrumented build stays dynamic; release keeps the single-file static link.
if(ENABLE_ASAN OR ENABLE_UBSAN)
    target_link_options(term-ime PRIVATE -Wl,--gc-sections)
else()
    target_link_options(term-ime PRIVATE -static -Wl,--gc-sections)
endif()

# Strip the release binary: symbol/debug tables are ~1.2M of the 5.4M output and
# serve no runtime purpose (5.4M -> 4.2M). User crash reports land on the
# released binary, not a symbolised one, so stripping costs nothing there.
# Opt out with -DSTRIP_RELEASE=OFF to keep symbols when debugging a release build.
option(STRIP_RELEASE "Strip symbols from the release binary" ON)
if(STRIP_RELEASE AND NOT CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_custom_command(TARGET term-ime POST_BUILD
        COMMAND ${CMAKE_STRIP} $<TARGET_FILE:term-ime>
        COMMENT "Stripping term-ime release binary")
endif()

# ============================================================
# Install
# ============================================================
# The application is the deliverable; term-ime-lib / term-terminal / term-core are
# internal static archives. They used to be installed with a five-file header set
# that did not close over its own includes (rime_engine.hpp needs rime_data.hpp and
# <rime_api.h>, language.hpp needs core/config.hpp), and none of rime-static / ftxui
# / uv_a or the terminal/ui/core headers were installed either — so the archives in
# the install tree could not be compiled against or linked. The engine library this
# project actually ships is librime-stl's own product, not these archives.
install(TARGETS term-ime
    RUNTIME DESTINATION bin
)

# `ti` is the primary command name (README); the release tarball ships both
# names but this install path only shipped term-ime, so a cmake --install user
# never got the documented short command. Relative symlink so the tree stays
# relocatable; DESTDIR is honoured for packagers.
install(CODE [[
    set(link "$ENV{DESTDIR}${CMAKE_INSTALL_PREFIX}/bin/ti")
    file(REMOVE "${link}")
    file(CREATE_LINK term-ime "${link}" SYMBOLIC)
    message(STATUS "Installing: ${link}")
]])

install(DIRECTORY data/translations DESTINATION share/term-ime)

# License texts must travel with an installed copy: the binary statically links
# several third-party libraries, and the rime-data ships LGPL-3.0/Apache-2.0
# files. LICENSES/ is generated by tools/collect-licenses.sh, so it is optional
# here -- a bare configure without running the script still installs the MIT text.
install(FILES ${CMAKE_SOURCE_DIR}/LICENSE DESTINATION share/term-ime)
if(EXISTS ${CMAKE_SOURCE_DIR}/LICENSES)
    install(DIRECTORY ${CMAKE_SOURCE_DIR}/LICENSES/ DESTINATION share/term-ime/LICENSES)
endif()

# Copy translation files
file(GLOB TRANSLATION_FILES "${CMAKE_SOURCE_DIR}/data/translations/*.json")
foreach(TRANSLATION_FILE ${TRANSLATION_FILES})
    get_filename_component(FILENAME ${TRANSLATION_FILE} NAME)
    configure_file(${TRANSLATION_FILE} ${CMAKE_BINARY_DIR}/data/translations/${FILENAME} COPYONLY)
endforeach()

# ----------------------------------------------------------------
# Bundled rime-data — copied to build/share/rime-data so the binary
# finds schemas with no system rime-data-luna-pinyin package.
#
# The dictionary data (dict.yaml + essay.txt + opencc) and the librime patches
# that consume it now live in one place: the deps/librime submodule, under
# deps/librime/dict/. Both used to be separate repos with separate version
# coordinates — and because term-ime pinned an *untagged* librime commit, the
# pair had no nameable version at all. One submodule, one tag.
#
# What stays in this repo is only term-ime's own schema/config; the fuzzy-pinyin
# trimming logic edits those schemas, so it stays coupled to the code.
#
# essay.txt is not optional: it is the preset vocabulary that
# use_preset_vocabulary: true loads word frequencies from. Without it candidates
# fall back to single chars sorted by Unicode (rare chars like 㘈 rank ahead of
# 你) and phrases like "你好" are missing entirely.
# ----------------------------------------------------------------
set(RIME_DATA_DEST ${CMAKE_BINARY_DIR}/share/rime-data)
file(MAKE_DIRECTORY ${RIME_DATA_DEST})
file(GLOB RIME_DATA_FILES "${CMAKE_SOURCE_DIR}/data/rime-data/*.yaml")
foreach(RIME_DATA_FILE ${RIME_DATA_FILES})
    get_filename_component(NAME ${RIME_DATA_FILE} NAME)
    configure_file(${RIME_DATA_FILE} ${RIME_DATA_DEST}/${NAME} COPYONLY)
endforeach()
set(DICT_DIR ${CMAKE_SOURCE_DIR}/deps/librime/dict)
if(NOT EXISTS ${DICT_DIR}/luna_pinyin.dict.yaml)
    message(FATAL_ERROR
        "Dictionary data missing at ${DICT_DIR}. Run: git submodule update --init --recursive")
endif()
# Copy the dictionary at build time, not configure time: the data lives in the
# deps/librime submodule, and a submodule update can change it without touching
# any tracked file here. configure_file would silently serve stale bytes until
# someone re-runs cmake; this ALL target re-syncs on every build (the copies are
# content-compared, so an unchanged dict costs nothing).
# dict/VERSION is the dictionary's own version coordinate (deps/librime/dict/
# README.md); shipping it next to the data makes a deployed tree self-describing
# and lets diagnostics name the exact dictionary a binary is running.
add_custom_target(rime-data ALL
    COMMAND ${CMAKE_COMMAND} -E make_directory ${RIME_DATA_DEST}/opencc
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${DICT_DIR}/luna_pinyin.dict.yaml ${RIME_DATA_DEST}/
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${DICT_DIR}/essay.txt ${RIME_DATA_DEST}/
    # Imported by luna_pinyin.dict.yaml (import_tables: [thuocl]); librime
    # resolves the import name against the shared data dir, so it must sit
    # beside the schema data, not only inside the submodule.
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${DICT_DIR}/thuocl.dict.yaml ${RIME_DATA_DEST}/
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${DICT_DIR}/VERSION ${RIME_DATA_DEST}/
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${DICT_DIR}/opencc ${RIME_DATA_DEST}/opencc
    # The shipped data dir mixes MIT / LGPL-3.0 / Apache-2.0 files; ship the
    # per-file grant alongside the bytes so a recipient of the tarball can see
    # which is which without going back to the source tree.
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${DICT_DIR}/LICENSE ${RIME_DATA_DEST}/LICENSE
    # The dir is filled from two sources with different grants: dict/ (above) and
    # this repo's data/rime-data/, whose schemas are LGPL-3.0 / BSD-3-Clause.
    # Kept as a second file rather than concatenated: -E cat needs CMake 3.18 and
    # the floor here is 3.14, and each grant stays traceable to its source dir.
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${CMAKE_SOURCE_DIR}/data/rime-data/LICENSE ${RIME_DATA_DEST}/LICENSE-schemas.txt
    COMMENT "Bundling rime dictionary data (luna_pinyin.dict.yaml / thuocl.dict.yaml / essay.txt / opencc/ / schemas / VERSION / LICENSE*)")
install(DIRECTORY ${RIME_DATA_DEST}/
        DESTINATION share/term-ime/rime-data)
# Expose the build-tree bundled data dir to C++.
target_compile_definitions(term-ime-lib PUBLIC
    RIME_BUNDLED_DATA_DIR="${CMAKE_BINARY_DIR}/share/rime-data")

# ============================================================
# Tests
# ============================================================
enable_testing()

# Test executable
add_executable(term-ime-tests
    tests/test_main.cpp
    tests/test_utf8.cpp
    tests/test_config.cpp
    tests/test_ime_contract.cpp
    tests/test_i18n.cpp
    tests/test_input_processor.cpp
    tests/test_pty.cpp
    tests/test_pty_stall.cpp
    tests/test_event_loop.cpp
    tests/test_language.cpp
    tests/test_child_output_filter.cpp
    tests/test_rime_engine.cpp
    tests/test_rime_data.cpp
    tests/test_renderer_filter.cpp
    tests/test_key_classification.cpp
)

target_link_libraries(term-ime-tests
    PRIVATE term-ime-lib
    PRIVATE term-core
    # test_renderer_filter.cpp includes ui/renderer.hpp, whose FTXUI types are
    # only headers until linked.
    PRIVATE ftxui::dom
    PRIVATE ftxui::screen
    PRIVATE GTest::gtest
    PRIVATE GTest::gtest_main
)

# UI JSX test
add_executable(test-ui-jsx
    tests/test_ui_jsx.cpp
)

target_link_libraries(test-ui-jsx
    PRIVATE term-terminal
    PRIVATE term-ime-lib
    PRIVATE spdlog::spdlog
    PRIVATE ftxui::dom
    PRIVATE ftxui::screen
)

# Settings test
add_executable(test-settings
    tests/test_settings.cpp
)

target_link_libraries(test-settings
    PRIVATE term-terminal
    PRIVATE term-core
    PRIVATE term-ime-lib
    PRIVATE spdlog::spdlog
    PRIVATE ftxui::dom
    PRIVATE ftxui::screen
)

# Settings panel rendering: the panel is 19 rows by design, so a short
# terminal used to clip it (and the focused row could fall off-screen). This
# renders at 20 and at 12/15 rows for every focus index.
add_executable(test-settings-render
    tests/test_settings_render.cpp
)

target_link_libraries(test-settings-render
    PRIVATE term-terminal
    PRIVATE term-core
    PRIVATE term-ime-lib
    PRIVATE spdlog::spdlog
    PRIVATE ftxui::dom
    PRIVATE ftxui::screen
)

# Input processor end-to-end test
add_executable(test-input-e2e
    tests/test_input_e2e.cpp
)

target_link_libraries(test-input-e2e
    PRIVATE term-core
    PRIVATE spdlog::spdlog
)

# Register tests with CTest
include(GoogleTest)
gtest_discover_tests(term-ime-tests)

# The hand-rolled checks above are programs with their own main() (non-zero exit
# on failure), so gtest_discover_tests does not apply — but they still have to be
# registered, or a local `ctest` silently skips them. ci.yml runs each binary by
# hand, which is why CI stayed green while the panel row-budget checks never
# appeared in `ctest -N`.
add_test(NAME ui-jsx COMMAND test-ui-jsx)
add_test(NAME settings COMMAND test-settings)
add_test(NAME settings-render COMMAND test-settings-render)
add_test(NAME input-e2e COMMAND test-input-e2e)

# `ti --help` must print usage and exit 0 without a TTY. Before, it was taken
# as a config path and started a terminal session.
add_test(NAME cli-help COMMAND term-ime --help)
set_tests_properties(cli-help PROPERTIES PASS_REGULAR_EXPRESSION "用法")

# The release tarball must pack reproducibly (same content, refreshed mtimes,
# same hash). tools/pack-release.sh is what release.yml and ci.yml call.
add_test(NAME pack-release COMMAND ${CMAKE_SOURCE_DIR}/tests/test_pack_release.sh)

# install.sh must eat the sidecar pack-release.sh writes (it verifies from the
# extraction dir); a prefixed name broke every fresh install from v1.3.1.
add_test(NAME install-sidecar COMMAND ${CMAKE_SOURCE_DIR}/tests/test_install_sidecar.sh)

# The customer-facing third-party manifest and the shipped LICENSES/ must agree
# in both directions.
add_test(NAME licenses-manifest COMMAND ${CMAKE_SOURCE_DIR}/tests/test_licenses_manifest.sh)

# Deterministic parser fuzzer: random byte streams split at random feed()
# boundaries, with resizes, checking geometry/cursor/grid invariants. The
# sanitizer job is where it earns its keep (ASan turns a bad grid index into a
# report); the Release run is the fast regression.
add_executable(fuzz-parser tests/fuzz_parser.cpp)
target_link_libraries(fuzz-parser PRIVATE term-terminal)
add_test(NAME fuzz-parser COMMAND fuzz-parser)

# Keyboard state machine fuzzer: biased byte streams through InputProcessor,
# with invariants (lone implies in_escape, forward implies data, bounded
# escape buffer, every state flushable, Ctrl+A Space always toggles).
add_executable(fuzz-input tests/fuzz_input.cpp)
target_link_libraries(fuzz-input PRIVATE term-core)
add_test(NAME fuzz-input COMMAND fuzz-input)

# Config loader fuzzer: one corrupted key at a time must not discard the
# others, sanitized fields stay in range, save/load round-trips, garbage bytes
# never throw.
add_executable(fuzz-config tests/fuzz_config.cpp)
target_link_libraries(fuzz-config PRIVATE term-core)
add_test(NAME fuzz-config COMMAND fuzz-config)

# Screen grid fuzzer: random public-API operations plus an alt-screen
# push/pop round trip, checking geometry/cursor/scroll-region/cell invariants
# after every step.
add_executable(fuzz-screen tests/fuzz_screen.cpp)
target_link_libraries(fuzz-screen PRIVATE term-terminal)
add_test(NAME fuzz-screen COMMAND fuzz-screen)

# Settings panel state machine fuzzer: focus/selection indices stay in range
# under arbitrary key values, and settings_apply() leaves a usable config.
add_executable(fuzz-settings tests/fuzz_settings.cpp)
target_link_libraries(fuzz-settings PRIVATE term-core ftxui::dom ftxui::screen)
add_test(NAME fuzz-settings COMMAND fuzz-settings)

