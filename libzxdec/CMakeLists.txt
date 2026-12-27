cmake_minimum_required(VERSION 3.20)
project(libzxdec VERSION 2.1.1 LANGUAGES C CXX)

# Determine whether we are building standalone (exported Apache-2.0 source tree)
# or in-tree as a subdirectory of the parent source repository.
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/zstd")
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
    set(ZXDEC_SIMDE_DIR    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/simde")
    set(ZXDEC_PCLMUL_CPP   "${CMAKE_CURRENT_SOURCE_DIR}/third_party/libdeflate/v22_pclmul.cpp")
    set(ZXDEC_RASTER_NEON_DIR "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps/raster_neon")
endif()

option(ZXDEC_BUILD_SHARED "Build libzxdec shared library" ON)
option(ZXDEC_BUILD_STATIC "Build libzxdec static library" ON)
option(ZXDEC_BUILD_TOOLS "Build zxdec-bench CLI tool" ON)
option(ZXDEC_BUILD_EXAMPLES "Build OIIO and FFmpeg contract examples" ON)
option(ZXDEC_BUILD_TESTS "Build libzxdec unit and contract tests" ON)
option(ZXDEC_INSTALL "Install libzxdec libraries, headers, CMake config, and pkg-config files" ${ZXDEC_STANDALONE})
option(ZXDEC_USE_SYSTEM_ZSTD "Link against system libzstd instead of the vendored decompressor" OFF)
option(ZXDEC_USE_SYSTEM_LZ4 "Link against system liblz4 instead of the vendored decompressor" OFF)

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
set(_zxdec_pc_requires_private)

if(ZXDEC_USE_SYSTEM_ZSTD)
    find_path(ZXDEC_SYSTEM_ZSTD_INCLUDE_DIR zstd.h REQUIRED)
    find_library(ZXDEC_SYSTEM_ZSTD_LIBRARY NAMES zstd zstd_static libzstd REQUIRED)
    set(ZXDEC_ZSTD_INC_ACTIVE "${ZXDEC_SYSTEM_ZSTD_INCLUDE_DIR}")
    list(APPEND _zxdec_sys_libs "${ZXDEC_SYSTEM_ZSTD_LIBRARY}")
    list(APPEND _zxdec_pc_requires_private "libzstd")
else()
    set(ZXDEC_ZSTD_INC_ACTIVE "${ZXDEC_ZSTD_DIR}")
endif()

if(ZXDEC_USE_SYSTEM_LZ4)
    find_path(ZXDEC_SYSTEM_LZ4_INCLUDE_DIR lz4.h REQUIRED)
    find_library(ZXDEC_SYSTEM_LZ4_LIBRARY NAMES lz4 lz4_static liblz4 REQUIRED)
    set(ZXDEC_LZ4_INC_ACTIVE "${ZXDEC_SYSTEM_LZ4_INCLUDE_DIR}")
    list(APPEND _zxdec_sys_libs "${ZXDEC_SYSTEM_LZ4_LIBRARY}")
    list(APPEND _zxdec_pc_requires_private "liblz4")
else()
    set(ZXDEC_LZ4_INC_ACTIVE "${ZXDEC_LZ4_DIR}")
endif()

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
if(ZXDEC_ENABLE_X86_AVX2)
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
    $<$<BOOL:${ZXDEC_ENABLE_X86_AVX2}>:ZX_TILE_RUNTIME_DISPATCH=1>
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

# --- 7. Format 6: ZXV3D Public kind 1..4 Pure Decoder (Multi-Core + Runtime AVX2) ---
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
target_include_directories(zxdec_volume_obj PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/volume"
    "${CMAKE_CURRENT_SOURCE_DIR}/src/common"
    "${ZXDEC_CORE_INCLUDE}"
)

# --- 8. Unified C11 ABI Facade ---
add_library(zxdec_api_obj OBJECT "${CMAKE_CURRENT_SOURCE_DIR}/src/api/zxdec_capi.cpp")
zxdec_configure_obj(zxdec_api_obj)
target_compile_definitions(zxdec_api_obj PRIVATE ZXDEC_STATIC=1)
target_include_directories(zxdec_api_obj PRIVATE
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
    target_include_directories(zxdec_api_obj PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps"
        "${CMAKE_CURRENT_SOURCE_DIR}/internal_deps/src")
endif()

set(ZXDEC_ALL_OBJECTS
    $<TARGET_OBJECTS:zxdec_raster_obj>
    $<TARGET_OBJECTS:zxdec_tile_obj>
    $<TARGET_OBJECTS:zxdec_hdr_obj>
    $<TARGET_OBJECTS:zxdec_video_obj>
    $<TARGET_OBJECTS:zxdec_raw_obj>
    $<TARGET_OBJECTS:zxdec_volume_obj>
    $<TARGET_OBJECTS:zxdec_api_obj>
)
if(TARGET zxdec_entropy)
    list(PREPEND ZXDEC_ALL_OBJECTS $<TARGET_OBJECTS:zxdec_entropy>)
endif()

# --- 9. Static & Shared Library Targets ---
if(ZXDEC_BUILD_STATIC)
    add_library(zxdec_static STATIC ${ZXDEC_ALL_OBJECTS})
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
    set(_shared_extra)
    if(WIN32)
        list(APPEND _shared_extra "${CMAKE_CURRENT_SOURCE_DIR}/exports/libzxdec.def")
    endif()
    add_library(zxdec SHARED ${ZXDEC_ALL_OBJECTS} ${_shared_extra})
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

    add_executable(test_libzxdec_all6 "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_libzxdec_all6.cpp")
    target_compile_features(test_libzxdec_all6 PRIVATE cxx_std_20)
    target_include_directories(test_libzxdec_all6 PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src/common")
    target_link_libraries(test_libzxdec_all6 PRIVATE ${_zxdec_link_target})

    add_executable(test_oiio_contract
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/oiio_contract_adapter.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_oiio_contract.cpp"
    )
    target_compile_features(test_oiio_contract PRIVATE cxx_std_20)
    target_link_libraries(test_oiio_contract PRIVATE ${_zxdec_link_target})

    add_executable(test_ffmpeg_contract
        "${CMAKE_CURRENT_SOURCE_DIR}/examples/ffmpeg_contract_adapter.cpp"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_ffmpeg_contract.cpp"
    )
    target_compile_features(test_ffmpeg_contract PRIVATE cxx_std_20)
    target_link_libraries(test_ffmpeg_contract PRIVATE ${_zxdec_link_target})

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

    set(_fixture_dir "${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
    add_test(NAME libzxdec_capi COMMAND test_libzxdec_capi)
    add_test(NAME libzxdec_all6 COMMAND test_libzxdec_all6 "${_fixture_dir}")
    add_test(NAME libzxdec_all6_scalar COMMAND test_libzxdec_all6 "${_fixture_dir}")
    add_test(NAME libzxdec_oiio_contract COMMAND test_oiio_contract "${_fixture_dir}")
    add_test(NAME libzxdec_ffmpeg_contract COMMAND test_ffmpeg_contract "${_fixture_dir}")
    set(_zxdec_std_tests libzxdec_capi libzxdec_all6 libzxdec_all6_scalar libzxdec_oiio_contract libzxdec_ffmpeg_contract)
    if(NOT ZXDEC_USE_SYSTEM_ZSTD)
        add_test(NAME libzxdec_zstd_dctx_reuse COMMAND test_libzxdec_zstd_dctx_reuse)
        list(APPEND _zxdec_std_tests libzxdec_zstd_dctx_reuse)
    endif()
    if(ZXDEC_BUILD_TOOLS)
        add_test(NAME libzxdec_bench_smoke COMMAND zxdec-bench --threads 1 --iters 2 --verify-sha256 --dir "${_fixture_dir}")
        add_test(NAME libzxdec_bench_mt COMMAND zxdec-bench --threads 4 --iters 2 --verify-sha256 --dir "${_fixture_dir}")
        list(APPEND _zxdec_std_tests libzxdec_bench_smoke libzxdec_bench_mt)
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
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/LICENSE" "${CMAKE_CURRENT_SOURCE_DIR}/NOTICE"
        DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/libzxdec"
    )
endif()
