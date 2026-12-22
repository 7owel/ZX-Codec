# SPDX-License-Identifier: Apache-2.0
# Copyright (c) 2026-2027 ZhenXiang (Wuxi) Technology Co., Ltd.
cmake_minimum_required(VERSION 3.19)
project(zx_zxi_ref VERSION 2.0.0 LANGUAGES C)

set(ref_standalone OFF)
if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
    set(ref_standalone ON)
    include(CTest)
endif()
option(ZX_ZXI_REF_WERROR "Treat library warnings as errors" OFF)
option(ZX_ZXI_REF_INSTALL "Install the library and package metadata" ${ref_standalone})
option(ZX_ZXI_REF_EXAMPLE "Build the minimal decoder" ${ref_standalone})
option(ZX_ZXI_REF_ZSTD "Enable external libzstd in examples and tests" OFF)
include(GNUInstallDirs)

set(CMAKE_C_STANDARD 99)
set(CMAKE_C_STANDARD_REQUIRED YES)
set(CMAKE_C_EXTENSIONS NO)
add_library(zx_zxi_ref STATIC zx_zxi_ref.c)
add_library(zx_zxi_ref::zx_zxi_ref ALIAS zx_zxi_ref)
set_target_properties(zx_zxi_ref PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(zx_zxi_ref PUBLIC
    "$<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}>"
    "$<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>")
if(MSVC)
    target_compile_options(zx_zxi_ref PRIVATE /W4 $<$<BOOL:${ZX_ZXI_REF_WERROR}>:/WX>)
elseif(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(zx_zxi_ref PRIVATE -Wall -Wextra -pedantic
        $<$<BOOL:${ZX_ZXI_REF_WERROR}>:-Werror>)
endif()

if(ZX_ZXI_REF_INSTALL)
    include(CMakePackageConfigHelpers)
    set(pkgdir "${CMAKE_INSTALL_LIBDIR}/cmake/zx_zxi_ref")
    install(TARGETS zx_zxi_ref EXPORT zx_zxi_refTargets
        ARCHIVE DESTINATION "${CMAKE_INSTALL_LIBDIR}")
    install(FILES zx_zxi_ref.h DESTINATION "${CMAKE_INSTALL_INCLUDEDIR}")
    install(FILES LICENSE NOTICE THIRD_PARTY_NOTICES.txt
        DESTINATION "${CMAKE_INSTALL_DATADIR}/licenses/zx_zxi_ref")
    install(EXPORT zx_zxi_refTargets NAMESPACE zx_zxi_ref:: DESTINATION "${pkgdir}")
    configure_package_config_file(zx_zxi_refConfig.cmake.in
        "${CMAKE_CURRENT_BINARY_DIR}/zx_zxi_refConfig.cmake" INSTALL_DESTINATION "${pkgdir}")
    write_basic_package_version_file("${CMAKE_CURRENT_BINARY_DIR}/zx_zxi_refConfigVersion.cmake"
        COMPATIBILITY SameMajorVersion)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/zx_zxi_refConfig.cmake"
        "${CMAKE_CURRENT_BINARY_DIR}/zx_zxi_refConfigVersion.cmake" DESTINATION "${pkgdir}")
    # Resolve both paths from pcfiledir, including multiarch lib directories.
    file(RELATIVE_PATH pc_lib "${CMAKE_INSTALL_FULL_LIBDIR}/pkgconfig" "${CMAKE_INSTALL_FULL_LIBDIR}")
    file(RELATIVE_PATH pc_inc "${CMAKE_INSTALL_FULL_LIBDIR}/pkgconfig" "${CMAKE_INSTALL_FULL_INCLUDEDIR}")
    configure_file(zx_zxi_ref.pc.in zx_zxi_ref.pc @ONLY)
    install(FILES "${CMAKE_CURRENT_BINARY_DIR}/zx_zxi_ref.pc"
        DESTINATION "${CMAKE_INSTALL_LIBDIR}/pkgconfig")
endif()

if(ZX_ZXI_REF_ZSTD)
    find_path(ZX_ZSTD_INCLUDE_DIR zstd.h REQUIRED)
    find_library(ZX_ZSTD_LIBRARY NAMES zstd zstd_static libzstd REQUIRED)
endif()
function(ref_client target)
    target_link_libraries(${target} PRIVATE zx_zxi_ref::zx_zxi_ref)
    if(ZX_ZXI_REF_ZSTD)
        target_sources(${target} PRIVATE examples/zstd_callback.c)
        target_include_directories(${target} PRIVATE "${ZX_ZSTD_INCLUDE_DIR}")
        target_link_libraries(${target} PRIVATE "${ZX_ZSTD_LIBRARY}")
        target_compile_definitions(${target} PRIVATE REF_HAVE_ZSTD=1)
    endif()
endfunction()

if(ZX_ZXI_REF_EXAMPLE)
    add_executable(zx_zxi_ref_example examples/minimal.c)
    ref_client(zx_zxi_ref_example)
endif()

if(ref_standalone AND BUILD_TESTING)
    add_executable(zxi_ref_c99_test tests/reference.c)
    ref_client(zxi_ref_c99_test)
    set(vectors "${CMAKE_CURRENT_SOURCE_DIR}/vectors")
    add_test(NAME reference_vectors COMMAND "${CMAKE_COMMAND}"
        "-Ddriver=$<TARGET_FILE:zxi_ref_c99_test>" "-Droot=${vectors}"
        "-Dzstd=${ZX_ZXI_REF_ZSTD}" -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/vectors.cmake")
    if(ZX_ZXI_REF_ZSTD)
        add_test(NAME reference_zstd_window COMMAND zxi_ref_c99_test window_limit)
    endif()
    if(ZX_ZXI_REF_EXAMPLE)
        add_test(NAME reference_example COMMAND zx_zxi_ref_example valid/straight-icc.zxi)
        set_tests_properties(reference_example PROPERTIES WORKING_DIRECTORY "${vectors}")
        if(ZX_ZXI_REF_ZSTD)
            add_test(NAME reference_zstd_example COMMAND zx_zxi_ref_example valid/zstd.zxi)
            set_tests_properties(reference_zstd_example PROPERTIES WORKING_DIRECTORY "${vectors}")
        endif()
    endif()
    find_package(Python3 3.8 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME reference_python COMMAND "${Python3_EXECUTABLE}" -B
            "${CMAKE_CURRENT_SOURCE_DIR}/verify_reference.py" "$<TARGET_FILE:zxi_ref_c99_test>")
    endif()
endif()
