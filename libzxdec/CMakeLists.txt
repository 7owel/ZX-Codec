cmake_minimum_required(VERSION 3.20)
project(libzxdec VERSION 2.2.2 LANGUAGES C CXX)

# Determine whether we are building standalone (exported Apache-2.0 source tree)
# or in-tree as a subdirectory of the parent source repository.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps/host_reader")
    set(ZXDEC_STANDALONE ON)
    set(ZXDEC_CORE_INCLUDE "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps/include")
    set(ZXDEC_COMMON_DIR   "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps/src/common")
    set(ZXDEC_RASTER_DIR   "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps/host_reader/raster")
    set(ZXDEC_HOST_RDR_DIR "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps/host_reader")
    set(ZXDEC_TILE_HOST    "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps/host_reader/tile")
    set(ZXDEC_TILE_CORE    "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps/src/tile")
    set(ZXDEC_RAW_DIR      "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps/raw_headers")
    set(ZXDEC_VIDEO_DIR    "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps/src/video")
    set(ZXDEC_ZSTD_DIR     "${CMAKE_CURRENT_SOURCE_DIR}/third_party/zstd")
    set(ZXDEC_LZ4_DIR      "${CMAKE_CURRENT_SOURCE_DIR}/third_party/lz4")
    set(ZXDEC_PCLMUL_CPP   "${CMAKE_CURRENT_SOURCE_DIR}/third_party/libdeflate/v22_pclmul.cpp")
    set(ZXDEC_RASTER_NEON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps/raster_neon")
endif()

option(ZXDEC_BUILD_SHARED "Build libzxdec shared library" ON)
option(ZXDEC_BUILD_STATIC "Build libzxdec static library" ON)
option(ZXDEC_BUILD_TOOLS "Build zxdec-bench CLI tool" ON)
option(ZXDEC_BUILD_EXAMPLES "Build OIIO and FFmpeg contract examples" ON)
option(ZXDEC_BUILD_TESTS "Build libzxdec unit and contract tests" ON)
option(ZXDEC_INSTALL "Install libzxdec libraries, headers, CMake config, and pkg-config files" ${ZXDEC_STANDALONE})
option(ZXDEC_USE_SYSTEM_DEPS "Use system libzstd, liblz4, and SIMDe instead of vendored third_party copies" OFF)
option(ZXDEC_USE_SYSTEM_ZSTD "Link against system libzstd instead of the vendored decompressor" OFF)
option(ZXDEC_USE_SYSTEM_LZ4 "Link against system liblz4 instead of the vendored decompressor" OFF)

function(_zxdec_reject_vendored_path label candidate)
    if(NOT ZXDEC_USE_SYSTEM_DEPS OR NOT candidate)
        return()
    endif()
    file(REAL_PATH "${candidate}" _cand_real)
    file(REAL_PATH "${CMAKE_CURRENT_SOURCE_DIR}" _src_real)
    set(_is_in_tree FALSE)
    if(_cand_real STREQUAL _src_real)
        set(_is_in_tree TRUE)
    else()
        string(FIND "${_cand_real}" "${_src_real}/" _pos)
        if(_pos EQUAL 0)
            set(_is_in_tree TRUE)
        endif()
    endif()
    if(_is_in_tree)
        message(FATAL_ERROR
            "ZXDEC_USE_SYSTEM_DEPS=ON requires external ${label}; "
            "in-tree/vendored path '${candidate}' (resolved '${_cand_real}') is not allowed.")
    endif()
endfunction()

if(ZXDEC_USE_SYSTEM_DEPS)
    set(ZXDEC_USE_SYSTEM_ZSTD ON)
    set(ZXDEC_USE_SYSTEM_LZ4 ON)
endif()

if(ZXDEC_STANDALONE)
    set(_zxdec_vendored_simde "${CMAKE_CURRENT_SOURCE_DIR}/third_party/simde")
    if(ZXDEC_USE_SYSTEM_DEPS)
        if(DEFINED ZXDEC_SIMDE_DIR AND ZXDEC_SIMDE_DIR AND EXISTS "${_zxdec_vendored_simde}")
            file(REAL_PATH "${ZXDEC_SIMDE_DIR}" _zxdec_simde_real)
            file(REAL_PATH "${_zxdec_vendored_simde}" _zxdec_vendored_simde_real)
            if(_zxdec_simde_real STREQUAL _zxdec_vendored_simde_real)
                unset(ZXDEC_SIMDE_DIR CACHE)
            endif()
        endif()
        find_path(ZXDEC_SIMDE_DIR simde/x86/avx2.h REQUIRED)
        _zxdec_reject_vendored_path("SIMDe headers (ZXDEC_SIMDE_DIR)" "${ZXDEC_SIMDE_DIR}")
    else()
        # SIMD emulation is required by the portable video and RAW objects.
        find_path(ZXDEC_SIMDE_DIR simde/x86/avx2.h
            HINTS "${_zxdec_vendored_simde}" REQUIRED)
    endif()
endif()

# Detect x86_64 vs ARM64 for runtime SIMD dispatch.
if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64|x64)$" OR CMAKE_GENERATOR_PLATFORM MATCHES "^(x64|X64)$")
    set(_default_x86_avx2 ON)
else()
    set(_default_x86_avx2 OFF)
endif()
option(ZXDEC_ENABLE_X86_AVX2 "Enable runtime-dispatched AVX2/AVX-512 kernels on x86_64" ${_default_x86_avx2})

set(_zxdec_avx2_flags -mavx2 -mfma -mbmi2)
set(_zxdec_avx512_flags -mavx512f -mavx512dq -mavx512cd -mavx512bw -mavx512vl -mbmi2)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND CMAKE_CXX_COMPILER_VERSION VERSION_GREATER_EQUAL 19)
    list(APPEND _zxdec_avx512_flags -mevex512)
endif()

find_package(Threads REQUIRED)
include(GNUInstallDirs)
include(CMakePackageConfigHelpers)
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/zxdec_entropy.cmake")

set(_zxdec_zstd_prefix_hdr "${CMAKE_CURRENT_SOURCE_DIR}/src/common/zxdec_zstd_prefix.h")
set(_zxdec_lz4_prefix_hdr "${CMAKE_CURRENT_SOURCE_DIR}/src/common/zxdec_lz4_prefix.h")

set(_zxdec_sys_libs)
set(_zxdec_system_names)
set(_zxdec_pc_requires_private)

if(ZXDEC_USE_SYSTEM_ZSTD)
    find_path(ZXDEC_SYSTEM_ZSTD_INCLUDE_DIR zstd.h REQUIRED)
    _zxdec_reject_vendored_path("zstd.h (ZXDEC_SYSTEM_ZSTD_INCLUDE_DIR)" "${ZXDEC_SYSTEM_ZSTD_INCLUDE_DIR}")
    set(ZXDEC_ZSTD_INC_ACTIVE "${ZXDEC_SYSTEM_ZSTD_INCLUDE_DIR}")
    list(APPEND _zxdec_system_names zstd)
    list(APPEND _zxdec_pc_requires_private "libzstd")
else()
    set(ZXDEC_ZSTD_INC_ACTIVE "${ZXDEC_ZSTD_DIR}")
endif()

if(ZXDEC_USE_SYSTEM_LZ4)
    find_path(ZXDEC_SYSTEM_LZ4_INCLUDE_DIR lz4.h REQUIRED)
    _zxdec_reject_vendored_path("lz4.h (ZXDEC_SYSTEM_LZ4_INCLUDE_DIR)" "${ZXDEC_SYSTEM_LZ4_INCLUDE_DIR}")
    set(ZXDEC_LZ4_INC_ACTIVE "${ZXDEC_SYSTEM_LZ4_INCLUDE_DIR}")
    list(APPEND _zxdec_system_names lz4)
    list(APPEND _zxdec_pc_requires_private "liblz4")
else()
    set(ZXDEC_LZ4_INC_ACTIVE "${ZXDEC_LZ4_DIR}")
endif()

# Export namespaced targets rather than the producer's library paths.
foreach(_name IN LISTS _zxdec_system_names)
    string(TOUPPER "${_name}" _upper)
    find_library(ZXDEC_SYSTEM_${_upper}_LIBRARY NAMES ${_name} ${_name}_static lib${_name} REQUIRED)
    _zxdec_reject_vendored_path("system ${_name} library (ZXDEC_SYSTEM_${_upper}_LIBRARY)" "${ZXDEC_SYSTEM_${_upper}_LIBRARY}")
    add_library(libzxdec::system_${_name} UNKNOWN IMPORTED)
    set_target_properties(libzxdec::system_${_name} PROPERTIES
        IMPORTED_LOCATION "${ZXDEC_SYSTEM_${_upper}_LIBRARY}")
    list(APPEND _zxdec_sys_libs libzxdec::system_${_name})
endforeach()

function(zxdec_apply_vendor_prefixes target)
    if(NOT ZXDEC_USE_SYSTEM_ZSTD)
        if(MSVC)
            target_compile_options(${target} PRIVATE "/FI${_zxdec_zstd_prefix_hdr}")
        else()
            target_compile_options(${target} PRIVATE "SHELL:-include \"${_zxdec_zstd_prefix_hdr}\"")
        endif()
    endif()
    if(NOT ZXDEC_USE_SYSTEM_LZ4)
        if(MSVC)
            target_compile_options(${target} PRIVATE "/FI${_zxdec_lz4_prefix_hdr}")
        else()
            target_compile_options(${target} PRIVATE "SHELL:-include \"${_zxdec_lz4_prefix_hdr}\"")
        endif()
    endif()
endfunction()

# --- 1. Pure-Decode Entropy (ZERO ZSTD_compress* / ZERO LZ4_compress*, private symbol-prefixed) ---
set(_zxdec_entropy_srcs)
if(NOT ZXDEC_USE_SYSTEM_ZSTD OR NOT ZXDEC_USE_SYSTEM_LZ4)
    zxdec_prepare_entropy("${ZXDEC_ZSTD_DIR}" "${ZXDEC_LZ4_DIR}" ZXDEC_ZSTD_READ_C ZXDEC_LZ4_READ_C)
    if(NOT ZXDEC_USE_SYSTEM_ZSTD)
        list(APPEND _zxdec_entropy_srcs "${ZXDEC_ZSTD_READ_C}")
    endif()
    if(NOT ZXDEC_USE_SYSTEM_LZ4)
        list(APPEND _zxdec_entropy_srcs "${ZXDEC_LZ4_READ_C}")
    endif()
    add_library(zxdec_entropy OBJECT ${_zxdec_entropy_srcs})
    target_include_directories(zxdec_entropy PRIVATE "${ZXDEC_ZSTD_INC_ACTIVE}" "${ZXDEC_LZ4_INC_ACTIVE}")
    target_compile_definitions(zxdec_entropy PRIVATE ZSTD_DISABLE_ASM DYNAMIC_BMI2=0)
    set_target_properties(zxdec_entropy PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON POSITION_INDEPENDENT_CODE ON)
    zxdec_apply_vendor_prefixes(zxdec_entropy)
    if(MSVC)
        target_compile_options(zxdec_entropy PRIVATE /utf-8 /Gy /Gw /bigobj)
    else()
        target_compile_options(zxdec_entropy PRIVATE -fvisibility=hidden -ffunction-sections -fdata-sections)
        target_compile_definitions(zxdec_entropy PRIVATE
            ZSTDLIB_VISIBILITY= ZSTDERRORLIB_VISIBILITY= ZDICTLIB_VISIBILITY= LZ4LIB_VISIBILITY=)
    endif()
endif()

# Helper to configure pure-decode C++20 object libraries cleanly (0 PE TLS, hidden symbols).
function(zxdec_configure_obj target)
    target_compile_features(${target} PRIVATE cxx_std_20)
    set_target_properties(${target} PROPERTIES
        CXX_EXTENSIONS OFF
        POSITION_INDEPENDENT_CODE ON
        CXX_VISIBILITY_PRESET hidden
        VISIBILITY_INLINES_HIDDEN ON
    )
    target_compile_definitions(${target} PRIVATE
        ZX_READ_ONLY_BUILD=1
        ZX_EXPORTER_PUBLIC_READ=1
        ZX_NO_THREAD_LOCAL_SCRATCH=1
        ZX_INTERNAL_COMPONENT_ABI=1
        ZXI_STATIC=1
        ZXV1_STATIC=1
        ZXV1_UNLOADABLE=1
        ZXV1_ALPHA_SURFACE=0
        ZXDEC_PUBLIC_VIDEO_STRIP=1
        $<$<BOOL:${ZXDEC_ENABLE_X86_AVX2}>:ZXDEC_ENABLE_X86_AVX2=1>
        $<$<BOOL:${ZXDEC_ENABLE_X86_AVX2}>:ZX_NATIVE_X86_AVX2=1>
    )
    zxdec_apply_vendor_prefixes(${target})
    # GNU objcopy cannot localize STB_GNU_UNIQUE in the merged ELF object.
    if(ZXDEC_BUILD_STATIC AND CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_compile_options(${target} PRIVATE "$<$<COMPILE_LANG_AND_ID:CXX,GNU>:-fno-gnu-unique>")
    endif()
    if(WIN32 OR APPLE)
        set(_private "${CMAKE_CURRENT_SOURCE_DIR}/src/common/private_names.h")
        if(MSVC)
            target_compile_options(${target} PRIVATE "/FI${_private}")
        else()
            target_compile_options(${target} PRIVATE "SHELL:-include \"${_private}\"")
        endif()
    endif()
    if(WIN32)
        target_compile_definitions(${target} PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE)
    endif()
    if(MSVC)
        target_compile_options(${target} PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/utf-8;/EHsc;/bigobj;/Gy;/Gw;/Zc:inline>")
    else()
        target_compile_options(${target} PRIVATE -fvisibility=hidden -ffunction-sections -fdata-sections -fno-fast-math)
        target_compile_definitions(${target} PRIVATE ZX_SIMDE_AGGREGATE_AVX=1)
    endif()
endfunction()

# --- 2. Format 1: ZXI & ZXIL v1 Pure Decoder (Multi-Core + Runtime AVX2/AVX-512/NEON) ---
set(ZXDEC_RASTER_CODEC "${ZXDEC_RASTER_DIR}/codec")
set(ZXDEC_RASTER_SRCS
    "${ZXDEC_RASTER_DIR}/io.cpp"
    "${ZXDEC_RASTER_DIR}/raster.cpp"
    "${ZXDEC_RASTER_DIR}/layers.cpp"
    "${ZXDEC_RASTER_DIR}/capi.cpp"
    "${ZXDEC_RASTER_CODEC}/zxi8.cpp"
    "${ZXDEC_RASTER_CODEC}/zxi16.cpp"
    "${ZXDEC_RASTER_CODEC}/w102_photo_fast.cpp"
    "${ZXDEC_RASTER_CODEC}/tight/tight.cpp"
    "${ZXDEC_RASTER_CODEC}/tight/dispatch.cpp"
    "${ZXDEC_RASTER_CODEC}/highdepth/highdepth_decode.cpp"
    "${ZXDEC_RASTER_CODEC}/portable.cpp"
)
if(ZXDEC_ENABLE_X86_AVX2)
    list(APPEND ZXDEC_RASTER_SRCS
        "${ZXDEC_RASTER_CODEC}/zxi8_avx2.cpp"
        "${ZXDEC_RASTER_CODEC}/tight/simd_avx2.cpp"
        "${ZXDEC_RASTER_CODEC}/tight/simd_avx512.cpp"
    )
    if(MSVC)
        set_source_files_properties(
            "${ZXDEC_RASTER_CODEC}/zxi8_avx2.cpp"
            "${ZXDEC_RASTER_CODEC}/tight/simd_avx2.cpp"
            PROPERTIES COMPILE_OPTIONS /arch:AVX2)
        set_source_files_properties(
            "${ZXDEC_RASTER_CODEC}/tight/simd_avx512.cpp"
            PROPERTIES COMPILE_OPTIONS /arch:AVX512)
    else()
        set_source_files_properties(
            "${ZXDEC_RASTER_CODEC}/zxi8_avx2.cpp"
            "${ZXDEC_RASTER_CODEC}/tight/simd_avx2.cpp"
            PROPERTIES COMPILE_OPTIONS "${_zxdec_avx2_flags}")
        set_source_files_properties(
            "${ZXDEC_RASTER_CODEC}/tight/simd_avx512.cpp"
            PROPERTIES COMPILE_OPTIONS "${_zxdec_avx512_flags}")
    endif()
elseif(CMAKE_SYSTEM_PROCESSOR MATCHES "^(aarch64|ARM64|arm64)$")
    if(EXISTS "${ZXDEC_RASTER_NEON_DIR}/simd_neon.cpp")
        list(APPEND ZXDEC_RASTER_SRCS "${ZXDEC_RASTER_NEON_DIR}/simd_neon.cpp")
    endif()
endif()

add_library(zxdec_raster_obj OBJECT ${ZXDEC_RASTER_SRCS})
zxdec_configure_obj(zxdec_raster_obj)
if(ZXDEC_ENABLE_X86_AVX2)
    target_compile_definitions(zxdec_raster_obj PRIVATE ZXI_X86 ZX_TREE_X86 ZXMT_SIMD ZX_RANS_BRANCHLESS)
else()
    target_compile_definitions(zxdec_raster_obj PRIVATE W272_NO_X86_SIMD=1)
endif()
target_include_directories(zxdec_raster_obj PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src/common"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/internal_api"
    "${ZXDEC_CORE_INCLUDE}"
    "${ZXDEC_COMMON_DIR}"
    "${ZXDEC_HOST_RDR_DIR}"
    "${ZXDEC_RASTER_CODEC}"
    "${ZXDEC_RASTER_CODEC}/tight"
    "${ZXDEC_ZSTD_INC_ACTIVE}"
    "${ZXDEC_SIMDE_DIR}"
)
if(ZXDEC_STANDALONE)
    target_include_directories(zxdec_raster_obj PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps"
        "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps/src")
endif()
if(MSVC)
    target_compile_options(zxdec_raster_obj PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/FI${ZXDEC_HOST_RDR_DIR}/host_constant.hpp>")
else()
    target_compile_options(zxdec_raster_obj PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include \"${ZXDEC_HOST_RDR_DIR}/host_constant.hpp\">")
endif()

# --- 3. Format 2: ZXIL v2 / v2.2 Pure Whitelist Decoder (Multi-Core + Runtime PCLMUL) ---
set(ZXDEC_TILE_SRCS
    "${CMAKE_CURRENT_SOURCE_DIR}/src/tile/container_decode.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/tile/tile_decode.cpp"
)
set(_zxdec_pclmul OFF)
if(ZXDEC_ENABLE_X86_AVX2 AND EXISTS "${ZXDEC_PCLMUL_CPP}")
    set(_zxdec_pclmul ON)
    list(APPEND ZXDEC_TILE_SRCS "${ZXDEC_PCLMUL_CPP}")
    if(NOT MSVC)
        set_source_files_properties("${ZXDEC_PCLMUL_CPP}" PROPERTIES COMPILE_OPTIONS "-mpclmul;-msse4.1")
    endif()
endif()

add_library(zxdec_tile_obj OBJECT ${ZXDEC_TILE_SRCS})
zxdec_configure_obj(zxdec_tile_obj)
target_compile_definitions(zxdec_tile_obj PRIVATE
    zx=zxdec_tile_ns
    ZX_TILE_HOST_READER=1
    $<$<BOOL:${_zxdec_pclmul}>:ZX_TILE_RUNTIME_DISPATCH=1>
)
target_include_directories(zxdec_tile_obj PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/common"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/internal_api"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/tile"
    "${ZXDEC_CORE_INCLUDE}"
    "${ZXDEC_COMMON_DIR}"
    "${ZXDEC_HOST_RDR_DIR}"
    "${ZXDEC_TILE_HOST}"
    "${ZXDEC_TILE_CORE}"
    "${ZXDEC_RASTER_CODEC}"
    "${ZXDEC_ZSTD_INC_ACTIVE}"
    "${ZXDEC_SIMDE_DIR}"
)
if(ZXDEC_STANDALONE)
    target_include_directories(zxdec_tile_obj PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps"
        "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps/src")
endif()
if(MSVC)
    target_compile_options(zxdec_tile_obj PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/FI${ZXDEC_HOST_RDR_DIR}/host_constant.hpp>")
else()
    target_compile_options(zxdec_tile_obj PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include \"${ZXDEC_HOST_RDR_DIR}/host_constant.hpp\">")
endif()

# --- 4. Format 3: ZXF2 Pure Decoder (Multi-Core + Runtime AVX2/AVX-512/NEON) ---
set(ZXDEC_HDR_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/src/hdr/hdr_decode.cpp")
if(ZXDEC_ENABLE_X86_AVX2)
    list(APPEND ZXDEC_HDR_SRCS
        "${CMAKE_CURRENT_SOURCE_DIR}/src/hdr/hdr_decode_avx2.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/hdr/hdr_decode_avx512.cpp"
    )
    if(MSVC)
        set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/src/hdr/hdr_decode_avx2.cpp" PROPERTIES COMPILE_OPTIONS /arch:AVX2)
        set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/src/hdr/hdr_decode_avx512.cpp" PROPERTIES COMPILE_OPTIONS /arch:AVX512)
    else()
        set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/src/hdr/hdr_decode_avx2.cpp" PROPERTIES COMPILE_OPTIONS "${_zxdec_avx2_flags}")
        set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/src/hdr/hdr_decode_avx512.cpp"
            PROPERTIES COMPILE_OPTIONS "${_zxdec_avx512_flags}")
    endif()
endif()
add_library(zxdec_hdr_obj OBJECT ${ZXDEC_HDR_SRCS})
zxdec_configure_obj(zxdec_hdr_obj)
target_include_directories(zxdec_hdr_obj PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/hdr"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/common"
    "${ZXDEC_CORE_INCLUDE}"
    "${ZXDEC_ZSTD_INC_ACTIVE}"
    "${ZXDEC_LZ4_INC_ACTIVE}"
)

# --- 5. Format 4: ZXV1 Pure Decoder (Multi-Core + Runtime AVX2/NEON) ---
if(ZXDEC_STANDALONE)
    set(ZXDEC_VIDEO_FRAME_CPP "${ZXDEC_VIDEO_DIR}/core/frame_decode.cpp")
    set(ZXDEC_VIDEO_AVX2_CPP "${ZXDEC_VIDEO_DIR}/core/frame_decode_avx2.cpp")
endif()

set(ZXDEC_VIDEO_SRCS
    "${ZXDEC_VIDEO_FRAME_CPP}"
    "${ZXDEC_VIDEO_DIR}/zxv1_capi_decode.cpp"
)
if(ZXDEC_ENABLE_X86_AVX2)
    list(APPEND ZXDEC_VIDEO_SRCS "${ZXDEC_VIDEO_AVX2_CPP}")
    if(MSVC)
        set_source_files_properties("${ZXDEC_VIDEO_AVX2_CPP}" PROPERTIES COMPILE_OPTIONS /arch:AVX2)
    else()
        set_source_files_properties("${ZXDEC_VIDEO_AVX2_CPP}" PROPERTIES COMPILE_OPTIONS "-mavx2;-mfma;-mbmi2")
    endif()
endif()
add_library(zxdec_video_obj OBJECT ${ZXDEC_VIDEO_SRCS})
zxdec_configure_obj(zxdec_video_obj)
if(ZXDEC_ENABLE_X86_AVX2)
    target_compile_definitions(zxdec_video_obj PRIVATE ZX_VIDEO_RUNTIME_DISPATCH)
endif()
target_include_directories(zxdec_video_obj PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/src/common"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/internal_api"
    "${ZXDEC_VIDEO_DIR}/core"
    "${ZXDEC_VIDEO_DIR}"
    "${ZXDEC_CORE_INCLUDE}"
    "${ZXDEC_COMMON_DIR}"
    "${ZXDEC_ZSTD_INC_ACTIVE}"
    "${ZXDEC_SIMDE_DIR}"
)
if(ZXDEC_STANDALONE)
    target_include_directories(zxdec_video_obj PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps"
        "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps/src")
endif()

# --- 6. Format 5: ZXRAW Pure Decoder (Multi-Core + Runtime AVX2/SIMDe NEON) ---
set(ZXDEC_RAW_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/src/raw/raw_decode.cpp")
if(ZXDEC_ENABLE_X86_AVX2)
    list(APPEND ZXDEC_RAW_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/src/raw/raw_decode_avx2.cpp")
    if(MSVC)
        set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/src/raw/raw_decode_avx2.cpp" PROPERTIES COMPILE_OPTIONS /arch:AVX2)
    else()
        set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/src/raw/raw_decode_avx2.cpp" PROPERTIES COMPILE_OPTIONS "-mavx2;-mfma;-mbmi2")
    endif()
endif()
add_library(zxdec_raw_obj OBJECT ${ZXDEC_RAW_SRCS})
zxdec_configure_obj(zxdec_raw_obj)
target_include_directories(zxdec_raw_obj PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/raw"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/common"
    "${ZXDEC_CORE_INCLUDE}"
    "${ZXDEC_COMMON_DIR}"
    "${ZXDEC_RAW_DIR}"
    "${ZXDEC_HOST_RDR_DIR}"
    "${ZXDEC_SIMDE_DIR}"
)
if(ZXDEC_STANDALONE)
    target_include_directories(zxdec_raw_obj PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps"
        "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps/src")
endif()
if(MSVC)
    target_compile_options(zxdec_raw_obj PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:/FI${ZXDEC_HOST_RDR_DIR}/host_constant.hpp>")
else()
    target_compile_options(zxdec_raw_obj PRIVATE "$<$<COMPILE_LANGUAGE:CXX>:SHELL:-include \"${ZXDEC_HOST_RDR_DIR}/host_constant.hpp\">")
endif()

# Stock SIMDe lacks the bundled aggregate-only AVX option. Keep portable
# x86 objects independent of the AVX vector ABI, without changing the
# runtime-dispatched AVX2 objects or the portable ARM implementation.
if(ZXDEC_STANDALONE AND _default_x86_avx2 AND NOT MSVC AND
   NOT ZXDEC_SIMDE_DIR STREQUAL "${CMAKE_CURRENT_SOURCE_DIR}/third_party/simde")
    set_property(SOURCE ${ZXDEC_TILE_SRCS} "${ZXDEC_VIDEO_FRAME_CPP}"
                 "${CMAKE_CURRENT_SOURCE_DIR}/src/raw/raw_decode.cpp"
                 APPEND PROPERTY COMPILE_DEFINITIONS SIMDE_NO_VECTOR=1)
endif()

# --- 7. Format 6: ZXV3D Public U16 kinds 1..4 and I16 kind 1 Pure Decoder (Multi-Core + Runtime AVX2) ---
set(ZXDEC_VOL_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/src/volume/volume_decode.cpp")
if(ZXDEC_ENABLE_X86_AVX2)
    list(APPEND ZXDEC_VOL_SRCS "${CMAKE_CURRENT_SOURCE_DIR}/src/volume/volume_decode_avx2.cpp")
    if(MSVC)
        set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/src/volume/volume_decode_avx2.cpp" PROPERTIES COMPILE_OPTIONS /arch:AVX2)
    else()
        set_source_files_properties("${CMAKE_CURRENT_SOURCE_DIR}/src/volume/volume_decode_avx2.cpp" PROPERTIES COMPILE_OPTIONS "-mavx2;-mfma;-mbmi2")
    endif()
endif()
add_library(zxdec_volume_obj OBJECT ${ZXDEC_VOL_SRCS})
zxdec_configure_obj(zxdec_volume_obj)
if(_zxdec_pclmul)
    target_compile_definitions(zxdec_volume_obj PRIVATE ZXDEC_VOL_PCLMUL=1)
    target_include_directories(zxdec_volume_obj PRIVATE "${ZXDEC_TILE_CORE}")
endif()
target_include_directories(zxdec_volume_obj PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/volume"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/common"
    "${ZXDEC_CORE_INCLUDE}"
    "${ZXDEC_HOST_RDR_DIR}"
)

# --- 8. Unified C11 ABI Facade ---
function(zxdec_api_object target mode)
    add_library(${target} OBJECT "${CMAKE_CURRENT_SOURCE_DIR}/src/api/zxdec_capi.cpp")
    zxdec_configure_obj(${target})
    target_compile_definitions(${target} PRIVATE ${mode}=1)
    target_include_directories(${target} PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/include"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/api"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/common"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/internal_api"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/hdr"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/raw"
        "${CMAKE_CURRENT_SOURCE_DIR}/src/volume"
        "${ZXDEC_CORE_INCLUDE}"
        "${ZXDEC_COMMON_DIR}"
        "${ZXDEC_HOST_RDR_DIR}"
        "${ZXDEC_VIDEO_DIR}"
        "${ZXDEC_VIDEO_DIR}/core"
        "${ZXDEC_ZSTD_INC_ACTIVE}"
        "${ZXDEC_SIMDE_DIR}"
    )
    if(ZXDEC_STANDALONE)
        target_include_directories(${target} PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps"
            "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps/src")
    endif()
endfunction()

set(_zxdec_obj_targets zxdec_raster_obj zxdec_tile_obj zxdec_hdr_obj
    zxdec_video_obj zxdec_raw_obj zxdec_volume_obj)
if(TARGET zxdec_entropy)
    list(PREPEND _zxdec_obj_targets zxdec_entropy)
endif()
set(ZXDEC_ALL_OBJECTS)
foreach(_target IN LISTS _zxdec_obj_targets)
    list(APPEND ZXDEC_ALL_OBJECTS $<TARGET_OBJECTS:${_target}>)
endforeach()

# --- 9. Static & Shared Library Targets ---
if(ZXDEC_BUILD_STATIC)
    zxdec_api_object(zxdec_api_obj ZXDEC_STATIC)
    set(_objects ${ZXDEC_ALL_OBJECTS} $<TARGET_OBJECTS:zxdec_api_obj>)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux" OR ANDROID)
        # Resolve inter-object calls first. Flatten COMDAT groups before localizing
        # their signatures, so an unrelated link unit cannot discard a local target.
        set(_check "${CMAKE_CURRENT_SOURCE_DIR}/cmake/check_static.cmake")
        set(_out "${CMAKE_CURRENT_BINARY_DIR}/static-$<CONFIG>")
        set(_obj "${_out}/zxdec.o")
        # Keep long absolute object lists out of shell command lines.
        file(GENERATE OUTPUT "${_out}/objects.rsp" CONTENT "\"$<JOIN:${_objects},\"\n\">\"\n")
        add_custom_command(OUTPUT "${_obj}"
            COMMAND ${CMAKE_COMMAND} -E make_directory "${_out}"
            COMMAND ${CMAKE_COMMAND} "-DKEEP=${_out}/abi" -P "${_check}"
            COMMAND "${CMAKE_LINKER}" -r --force-group-allocation -o "${_out}/merged.o" "@${_out}/objects.rsp"
            COMMAND "${CMAKE_OBJCOPY}" "--keep-global-symbols=${_out}/abi" "${_out}/merged.o" "${_obj}"
            DEPENDS ${_objects} "${_out}/objects.rsp" "${_check}" "${CMAKE_CURRENT_SOURCE_DIR}/exports/libzxdec.def"
                    "${CMAKE_CURRENT_SOURCE_DIR}/exports/libzxdec.map" "${CMAKE_CURRENT_SOURCE_DIR}/include/zxdec/zxdec.h"
            COMMAND_EXPAND_LISTS VERBATIM)
        add_library(zxdec_static STATIC "${_obj}")
        # Order the recursive Make targets as well as tracking individual .o
        # timestamps in DEPENDS above. Both lists come from the same producers.
        add_dependencies(zxdec_static ${_zxdec_obj_targets} zxdec_api_obj)
        set_target_properties(zxdec_static PROPERTIES LINKER_LANGUAGE CXX)
        # Detect explicit ASan flags for the active configuration only.
        set(_asan 0)
        set(_address "(^|[ \t])-fsanitize=([^, \t]+,)*address(,|[ \t]|$)")
        if("${CMAKE_C_FLAGS} ${CMAKE_CXX_FLAGS}" MATCHES "${_address}")
            set(_asan 1)
        else()
            foreach(_cfg IN LISTS CMAKE_BUILD_TYPE CMAKE_CONFIGURATION_TYPES)
                string(TOUPPER "${_cfg}" _uc)
                if("${CMAKE_C_FLAGS_${_uc}} ${CMAKE_CXX_FLAGS_${_uc}}" MATCHES "${_address}")
                    set(_asan "$<OR:${_asan},$<CONFIG:${_cfg}>>")
                endif()
            endforeach()
        endif()
        add_custom_command(TARGET zxdec_static POST_BUILD
            COMMAND ${CMAKE_COMMAND} "-DNM=${CMAKE_NM}" "-DINPUT=$<TARGET_FILE:zxdec_static>"
                "-DCONFIG=$<CONFIG>" "-DASAN=${_asan}" -P "${_check}"
            VERBATIM)
    else()
        add_library(zxdec_static STATIC ${_objects})
    endif()
    add_library(libzxdec::static ALIAS zxdec_static)
    if(WIN32)
        set_target_properties(zxdec_static PROPERTIES EXPORT_NAME static OUTPUT_NAME zxdec_static)
    else()
        set_target_properties(zxdec_static PROPERTIES EXPORT_NAME static OUTPUT_NAME zxdec)
    endif()
    target_compile_definitions(zxdec_static PUBLIC ZXDEC_STATIC=1)
    target_include_directories(zxdec_static PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    )
    target_link_libraries(zxdec_static PUBLIC Threads::Threads ${_zxdec_sys_libs})
    if(APPLE)
        target_link_libraries(zxdec_static INTERFACE c++ m)
    elseif(UNIX)
        if(CMAKE_CXX_IMPLICIT_LINK_LIBRARIES MATCHES "(^|;)c\\+\\+(;|$)")
            target_link_libraries(zxdec_static INTERFACE c++ m)
        else()
            target_link_libraries(zxdec_static INTERFACE stdc++ m)
        endif()
    endif()
endif()

if(ZXDEC_BUILD_SHARED)
    zxdec_api_object(zxdec_dll_obj ZXDEC_BUILD_DLL)
    add_library(zxdec SHARED ${ZXDEC_ALL_OBJECTS} $<TARGET_OBJECTS:zxdec_dll_obj>)
    add_library(libzxdec::shared ALIAS zxdec)
    set_target_properties(zxdec PROPERTIES
        EXPORT_NAME shared
        VERSION ${PROJECT_VERSION}
        SOVERSION 1
        OUTPUT_NAME zxdec
    )
    target_include_directories(zxdec PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
    )
    target_link_libraries(zxdec PRIVATE Threads::Threads ${_zxdec_sys_libs})
    if(MSVC)
        target_link_options(zxdec PRIVATE /Brepro /OPT:REF /OPT:ICF /INCREMENTAL:NO)
    elseif(WIN32)
        target_link_options(zxdec PRIVATE -Wl,--exclude-all-symbols)
    elseif(APPLE)
        set(_export_syms "${CMAKE_CURRENT_BINARY_DIR}/libzxdec_darwin.syms")
        file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/exports/libzxdec.def" _def_lines)
        set(_sym_content "")
        foreach(_ln IN LISTS _def_lines)
            string(STRIP "${_ln}" _s)
            if(_s AND NOT _s STREQUAL "EXPORTS")
                string(APPEND _sym_content "_${_s}\n")
            endif()
        endforeach()
        file(WRITE "${_export_syms}" "${_sym_content}")
        target_link_options(zxdec PRIVATE "-Wl,-exported_symbols_list,${_export_syms}" -Wl,-dead_strip)
    else()
        set_property(TARGET zxdec APPEND PROPERTY LINK_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/exports/libzxdec.map")
        target_link_options(zxdec PRIVATE
            "-Wl,--version-script=${CMAKE_CURRENT_SOURCE_DIR}/exports/libzxdec.map"
            -Wl,--gc-sections)
    endif()
endif()

set(_zxdec_link_target zxdec)
if(NOT ZXDEC_BUILD_SHARED AND ZXDEC_BUILD_STATIC)
    set(_zxdec_link_target zxdec_static)
endif()

# --- 10. Tools, Examples & Tests ---
if(ZXDEC_BUILD_TOOLS)
    add_executable(zxdec-bench "${CMAKE_CURRENT_SOURCE_DIR}/tools/zxdec_bench.cpp")
    target_compile_features(zxdec-bench PRIVATE cxx_std_20)
    target_include_directories(zxdec-bench PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/common")
    target_link_libraries(zxdec-bench PRIVATE ${_zxdec_link_target})
    if(MSVC)
        target_compile_options(zxdec-bench PRIVATE /utf-8 /EHsc /Gy /Gw)
        target_link_options(zxdec-bench PRIVATE /Brepro /OPT:REF /OPT:ICF)
    endif()
endif()

if(ZXDEC_BUILD_EXAMPLES)
    add_library(zxdec_oiio_example_obj OBJECT "${CMAKE_CURRENT_SOURCE_DIR}/examples/oiio_contract_adapter.cpp")
    target_compile_features(zxdec_oiio_example_obj PRIVATE cxx_std_20)
    target_link_libraries(zxdec_oiio_example_obj PRIVATE ${_zxdec_link_target})
    add_library(zxdec_ffmpeg_example_obj OBJECT "${CMAKE_CURRENT_SOURCE_DIR}/examples/ffmpeg_contract_adapter.cpp")
    target_compile_features(zxdec_ffmpeg_example_obj PRIVATE cxx_std_20)
    target_link_libraries(zxdec_ffmpeg_example_obj PRIVATE ${_zxdec_link_target})
    if(MSVC)
        foreach(_ex IN ITEMS zxdec_oiio_example_obj zxdec_ffmpeg_example_obj)
            target_compile_options(${_ex} PRIVATE /utf-8 /EHsc)
        endforeach()
    endif()
endif()

if(ZXDEC_BUILD_TESTS)
    if(ZXDEC_STANDALONE)
        enable_testing()
    endif()

    add_executable(test_libzxdec_capi "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_libzxdec_capi.c")
    set_target_properties(test_libzxdec_capi PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
    target_link_libraries(test_libzxdec_capi PRIVATE ${_zxdec_link_target})

    add_executable(test_streaming tests/test_streaming.cpp)
    target_compile_features(test_streaming PRIVATE cxx_std_20)
    target_link_libraries(test_streaming PRIVATE ${_zxdec_link_target} Threads::Threads)
    add_test(NAME libzxdec_streaming COMMAND test_streaming
             WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")

    add_executable(test_libzxdec_all6 "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_libzxdec_all6.cpp")
    target_compile_features(test_libzxdec_all6 PRIVATE cxx_std_20)
    target_include_directories(test_libzxdec_all6 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/common")
    target_link_libraries(test_libzxdec_all6 PRIVATE ${_zxdec_link_target})

    add_executable(test_hdr_batch tests/test_hdr_batch.cpp)
    target_compile_features(test_hdr_batch PRIVATE cxx_std_20)
    target_link_libraries(test_hdr_batch PRIVATE ${_zxdec_link_target} Threads::Threads)
    add_test(NAME libzxdec_hdr_batch COMMAND test_hdr_batch)
    add_test(NAME libzxdec_hdr_pool_threads COMMAND test_hdr_batch --pool-threads)

    add_executable(test_oiio_contract
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/oiio_contract_adapter.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_oiio_contract.cpp"
    )
    target_compile_features(test_oiio_contract PRIVATE cxx_std_20)
    target_link_libraries(test_oiio_contract PRIVATE ${_zxdec_link_target})

    add_executable(test_volume_types tests/test_volume_types.cpp)
    target_compile_features(test_volume_types PRIVATE cxx_std_20)
    target_link_libraries(test_volume_types PRIVATE ${_zxdec_link_target})
    add_test(NAME libzxdec_volume_types COMMAND test_volume_types)
    add_test(NAME libzxdec_volume_types_scalar COMMAND test_volume_types)
    set_property(TEST libzxdec_volume_types_scalar APPEND PROPERTY ENVIRONMENT "ZX_FORCE_SIMD=scalar")

    add_executable(test_volume_staging tests/test_volume_staging.cpp)
    target_compile_features(test_volume_staging PRIVATE cxx_std_20)
    target_link_libraries(test_volume_staging PRIVATE ${_zxdec_link_target})
    add_test(NAME libzxdec_volume_staging COMMAND test_volume_staging)

    add_executable(test_dedup tests/test_dedup.cpp)
    target_compile_features(test_dedup PRIVATE cxx_std_20)
    target_link_libraries(test_dedup PRIVATE ${_zxdec_link_target} Threads::Threads)
    add_test(NAME libzxdec_dedup COMMAND test_dedup
             WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")

    add_executable(test_ffmpeg_contract
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/ffmpeg_contract_adapter.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_ffmpeg_contract.cpp"
    )
    target_compile_features(test_ffmpeg_contract PRIVATE cxx_std_20)
    target_link_libraries(test_ffmpeg_contract PRIVATE ${_zxdec_link_target})

    add_executable(test_raw_roi tests/test_raw_roi.cpp)
    target_compile_features(test_raw_roi PRIVATE cxx_std_20)
    target_link_libraries(test_raw_roi PRIVATE ${_zxdec_link_target} Threads::Threads)
    add_test(NAME libzxdec_raw_roi COMMAND test_raw_roi
             WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
    add_test(NAME libzxdec_raw_callback_io COMMAND test_raw_roi --callback-io
             WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
    # Link the same objects directly so allocator faults stay in the test process
    # and the internal reader entry points need no public exports.
    if(ZXDEC_BUILD_STATIC)
        add_executable(test_tile_faults tests/test_tile_faults.cpp
            ${ZXDEC_ALL_OBJECTS} $<TARGET_OBJECTS:zxdec_api_obj>)
        zxdec_configure_obj(test_tile_faults)
        target_compile_definitions(test_tile_faults PRIVATE ZXDEC_STATIC=1)
        target_include_directories(test_tile_faults PRIVATE include "${ZXDEC_CORE_INCLUDE}")
        target_link_libraries(test_tile_faults PRIVATE Threads::Threads ${_zxdec_sys_libs})
        configure_file(tests/fixtures/sample.zxil tile-fault-input.zxil COPYONLY)
        add_test(NAME libzxdec_tile_faults COMMAND test_tile_faults)
    endif()

    add_executable(test_tile_io tests/test_tile_io.cpp)
    target_compile_features(test_tile_io PRIVATE cxx_std_20)
    target_link_libraries(test_tile_io PRIVATE ${_zxdec_link_target})
    add_test(NAME libzxdec_tile_callback_io COMMAND test_tile_io
             WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")

    if(NOT ZXDEC_USE_SYSTEM_ZSTD)
        add_executable(test_libzxdec_zstd_dctx_reuse
            "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_libzxdec_zstd_dctx_reuse.c"
            $<TARGET_OBJECTS:zxdec_entropy>
        )
        set_target_properties(test_libzxdec_zstd_dctx_reuse PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
        target_include_directories(test_libzxdec_zstd_dctx_reuse PRIVATE "${ZXDEC_ZSTD_INC_ACTIVE}")
        zxdec_apply_vendor_prefixes(test_libzxdec_zstd_dctx_reuse)
        target_link_libraries(test_libzxdec_zstd_dctx_reuse PRIVATE Threads::Threads)
        if(MSVC)
            target_compile_options(test_libzxdec_zstd_dctx_reuse PRIVATE /utf-8 /Gy /Gw)
            target_link_options(test_libzxdec_zstd_dctx_reuse PRIVATE /Brepro /OPT:REF /OPT:ICF)
        endif()
    endif()

    if(MSVC)
        foreach(_t IN ITEMS test_libzxdec_capi test_libzxdec_all6 test_oiio_contract test_ffmpeg_contract)
            target_compile_options(${_t} PRIVATE /utf-8 /Gy /Gw)
            target_link_options(${_t} PRIVATE /Brepro /OPT:REF /OPT:ICF)
        endforeach()
    endif()

    add_executable(test_read_workload tests/test_read_workload.cpp)
    target_compile_features(test_read_workload PRIVATE cxx_std_20)
    target_link_libraries(test_read_workload PRIVATE ${_zxdec_link_target} Threads::Threads)
    add_test(NAME libzxdec_read_workload COMMAND test_read_workload)

    set(_fixture_dir "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
    add_test(NAME libzxdec_capi COMMAND test_libzxdec_capi)
    add_test(NAME libzxdec_all6 COMMAND test_libzxdec_all6 "${_fixture_dir}")
    add_test(NAME libzxdec_all6_scalar COMMAND test_libzxdec_all6 "${_fixture_dir}")
    add_test(NAME libzxdec_oiio_contract COMMAND test_oiio_contract "${_fixture_dir}")
    add_test(NAME libzxdec_ffmpeg_contract COMMAND test_ffmpeg_contract "${_fixture_dir}")
    set(_zxdec_std_tests libzxdec_capi libzxdec_all6 libzxdec_all6_scalar libzxdec_oiio_contract libzxdec_ffmpeg_contract)
    list(APPEND _zxdec_std_tests libzxdec_streaming libzxdec_hdr_batch libzxdec_hdr_pool_threads libzxdec_raw_roi
        libzxdec_dedup libzxdec_read_workload libzxdec_volume_types libzxdec_volume_types_scalar
        libzxdec_raw_callback_io libzxdec_tile_callback_io libzxdec_volume_staging)
    if(NOT ZXDEC_USE_SYSTEM_ZSTD)
        add_test(NAME libzxdec_zstd_dctx_reuse COMMAND test_libzxdec_zstd_dctx_reuse)
        list(APPEND _zxdec_std_tests libzxdec_zstd_dctx_reuse)
    endif()
    if(ZXDEC_BUILD_TOOLS)
        add_test(NAME libzxdec_bench_smoke COMMAND zxdec-bench --threads 1 --iters 2 --verify-sha256 --dir "${_fixture_dir}")
        add_test(NAME libzxdec_bench_mt COMMAND zxdec-bench --threads 4 --iters 2 --verify-sha256 --dir "${_fixture_dir}")
        list(APPEND _zxdec_std_tests libzxdec_bench_smoke libzxdec_bench_mt)
    endif()
    add_executable(test_c11_boundaries tests/test_c11_boundaries.c)
    set_target_properties(test_c11_boundaries PROPERTIES C_STANDARD 11 C_STANDARD_REQUIRED ON C_EXTENSIONS OFF)
    target_link_libraries(test_c11_boundaries PRIVATE ${_zxdec_link_target})
    # These sources must stay C11. Use the C++ driver at link time for
    # instrumented decoder objects (including Clang's UBSan vptr runtime).
    set_property(TARGET test_libzxdec_capi test_c11_boundaries PROPERTY LINKER_LANGUAGE CXX)
    if(MSVC)
        target_compile_options(test_c11_boundaries PRIVATE /utf-8)
        target_compile_definitions(test_c11_boundaries PRIVATE _CRT_SECURE_NO_WARNINGS)
    endif()
    add_test(NAME libzxdec_c11_boundaries COMMAND test_c11_boundaries WORKING_DIRECTORY "${_fixture_dir}")
    list(APPEND _zxdec_std_tests libzxdec_c11_boundaries)

    set(ZXDEC_INVALID_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../reference/zxi_c99/vectors/invalid"
        CACHE PATH "C99 negative corpus (optional for source-only distribution)")
    if(IS_DIRECTORY "${ZXDEC_INVALID_DIR}")
        file(GLOB invalid_cases CONFIGURE_DEPENDS RELATIVE "${ZXDEC_INVALID_DIR}" "${ZXDEC_INVALID_DIR}/*.zxi")
        if(NOT invalid_cases)
            message(FATAL_ERROR "Empty C99 invalid corpus")
        endif()
        foreach(case IN LISTS invalid_cases)
            set(t "libzxdec_invalid_${case}")
            add_test(NAME "${t}" COMMAND test_c11_boundaries "${case}" WORKING_DIRECTORY "${ZXDEC_INVALID_DIR}")
            list(APPEND _zxdec_std_tests "${t}")
        endforeach()
    else()
        message(STATUS "C99 invalid vectors absent; set ZXDEC_INVALID_DIR to enable corpus tests")
    endif()
    if(WIN32 AND ZXDEC_BUILD_SHARED)
        if(NOT CMAKE_VERSION VERSION_GREATER_EQUAL "3.22")
            string(REPLACE ";" "\\;" _zxdec_win_path "$ENV{PATH}")
        endif()
        foreach(_tn IN LISTS _zxdec_std_tests)
            if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.22")
                set_tests_properties(${_tn} PROPERTIES
                    ENVIRONMENT_MODIFICATION "PATH=path_list_prepend:$<TARGET_FILE_DIR:zxdec>")
            else()
                set_property(TEST ${_tn} APPEND PROPERTY
                    ENVIRONMENT "PATH=$<TARGET_FILE_DIR:zxdec>\\;${_zxdec_win_path}")
            endif()
        endforeach()
    endif()
    set_property(TEST libzxdec_all6_scalar APPEND PROPERTY ENVIRONMENT "ZX_FORCE_SIMD=scalar")

endif()

# --- 11. Install / pkg-config / CMake Config ---
set(_zxdec_export_targets)
if(ZXDEC_BUILD_SHARED)
    list(APPEND _zxdec_export_targets zxdec)
endif()
if(ZXDEC_BUILD_STATIC)
    list(APPEND _zxdec_export_targets zxdec_static)
endif()

if(ZXDEC_BUILD_SHARED OR NOT WIN32)
    set(ZXDEC_PC_LIBS "-lzxdec")
    set(ZXDEC_PC_CFLAGS "")
    if(NOT ZXDEC_BUILD_SHARED)
        set(ZXDEC_PC_CFLAGS " -DZXDEC_STATIC=1")
    endif()
else()
    set(ZXDEC_PC_LIBS "-lzxdec_static")
    set(ZXDEC_PC_CFLAGS " -DZXDEC_STATIC=1")
endif()

if(APPLE)
    set(ZXDEC_PC_LIBS_PRIVATE "-lc++ -lpthread -lm")
elseif(UNIX)
    if(CMAKE_CXX_IMPLICIT_LINK_LIBRARIES MATCHES "(^|;)c\\+\\+(;|$)")
        set(ZXDEC_PC_LIBS_PRIVATE "-lc++ -lpthread -lm")
    else()
        set(ZXDEC_PC_LIBS_PRIVATE "-lstdc++ -lpthread -lm")
    endif()
else()
    set(ZXDEC_PC_LIBS_PRIVATE "")
endif()

if(_zxdec_pc_requires_private)
    string(JOIN ", " _zxdec_pc_req_joined ${_zxdec_pc_requires_private})
    set(ZXDEC_PC_REQUIRES_PRIVATE_LINE "Requires.private: ${_zxdec_pc_req_joined}\n")
else()
    set(ZXDEC_PC_REQUIRES_PRIVATE_LINE "")
endif()

# Relocatable paths relative to ${libdir}/pkgconfig so `cmake --install --prefix` always resolves cleanly.
file(RELATIVE_PATH ZXDEC_PC_LIBDIR_REL "${CMAKE_INSTALL_FULL_LIBDIR}/pkgconfig" "${CMAKE_INSTALL_FULL_LIBDIR}")
file(RELATIVE_PATH ZXDEC_PC_INCLUDEDIR_REL "${CMAKE_INSTALL_FULL_LIBDIR}/pkgconfig" "${CMAKE_INSTALL_FULL_INCLUDEDIR}")

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/libzxdec.pc.in"
    "${CMAKE_CURRENT_BINARY_DIR}/libzxdec.pc"
    @ONLY
)
configure_package_config_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/libzxdecConfig.cmake.in"
    "${CMAKE_CURRENT_BINARY_DIR}/libzxdecConfig.cmake"
    INSTALL_DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/libzxdec"
)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/libzxdecConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

if(_zxdec_export_targets)
    export(TARGETS ${_zxdec_export_targets}
        NAMESPACE libzxdec::
        FILE "${CMAKE_CURRENT_BINARY_DIR}/libzxdecTargets.cmake"
    )
endif()

if(ZXDEC_INSTALL)
    if(_zxdec_export_targets)
        install(TARGETS ${_zxdec_export_targets}
            EXPORT libzxdecTargets
            RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
            LIBRARY DESTINATION "${CMAKE_INSTALL_LIBDIR}"
            ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}"
        )
        install(EXPORT libzxdecTargets
            NAMESPACE libzxdec::
            DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/libzxdec"
        )
    endif()
    if(ZXDEC_BUILD_TOOLS)
        install(TARGETS zxdec-bench
            RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}"
        )
    endif()
    install(DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/include/zxdec"
        DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}"
    )
    install(FILES
        "${CMAKE_CURRENT_BINARY_DIR}/libzxdecConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/libzxdecConfigVersion.cmake"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/cmake/libzxdec"
    )
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/libzxdec.pc"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/pkgconfig"
    )
    include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/install_licenses.cmake")
    zxdec_install_licenses()
    if(ZXDEC_BUILD_TESTS AND _zxdec_export_targets)
        add_test(NAME libzxdec_install COMMAND "${CMAKE_COMMAND}"
            "-DBUILD_DIR=${CMAKE_CURRENT_BINARY_DIR}" "-DCONFIG=$<CONFIG>"
            "-DPREFIX=${CMAKE_CURRENT_BINARY_DIR}/test-install/$<CONFIG>"
            "-DDATADIR=${CMAKE_INSTALL_DATADIR}" "-DLIBDIR=${CMAKE_INSTALL_LIBDIR}"
            "-DBUNDLE_ZSTD=$<NOT:$<BOOL:${ZXDEC_USE_SYSTEM_ZSTD}>>"
            "-DBUNDLE_LZ4=$<NOT:$<BOOL:${ZXDEC_USE_SYSTEM_LZ4}>>"
            "-DBUNDLE_SIMDE=$<STREQUAL:${ZXDEC_SIMDE_DIR},${CMAKE_CURRENT_SOURCE_DIR}/third_party/simde>"
            "-DBUNDLE_LIBDEFLATE=${_zxdec_pclmul}"
            -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/check_install.cmake")
    endif()
endif()
