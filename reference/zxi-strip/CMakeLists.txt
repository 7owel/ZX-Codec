cmake_minimum_required(VERSION 3.20)
project(zxi_strip VERSION 1.0.1 LANGUAGES CXX)

find_package(Threads REQUIRED)
if(MSVC)
    # The staged Windows executable carries its C++ runtime.
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

add_library(zxi_strip_core STATIC
    src/container.cpp
    highdepth/highdepth.cpp
)
add_subdirectory(tight)
target_compile_features(zxi_strip_core PUBLIC cxx_std_20)
target_include_directories(zxi_strip_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_include_directories(zxi_strip_core PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(zxi_strip_core PRIVATE zxi_strip_kernels Threads::Threads)
set_target_properties(zxi_strip_core PROPERTIES CXX_EXTENSIONS OFF)

add_executable(zxi_strip src/main.cpp src/tiff.cpp)
target_link_libraries(zxi_strip PRIVATE zxi_strip_core)
target_compile_definitions(zxi_strip PRIVATE ZXI_STRIP_VERSION="${PROJECT_VERSION}")
set_target_properties(zxi_strip PROPERTIES CXX_EXTENSIONS OFF)
if(MINGW)
    target_link_options(zxi_strip PRIVATE -municode)
endif()

option(BUILD_TESTING "Run the standalone CLI round-trip tests" OFF)
include(CTest)
if(BUILD_TESTING)
    find_package(Python3 3.10 REQUIRED COMPONENTS Interpreter)
    add_test(NAME cli-bit-exact
        COMMAND "${Python3_EXECUTABLE}" -B -X utf8
            "${CMAKE_CURRENT_SOURCE_DIR}/bench/check_depth_and_roi.py"
            --exe "$<TARGET_FILE:zxi_strip>" --standalone)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/../../samples/verify_samples.py")
        add_test(NAME public-vectors-interop
            COMMAND "${Python3_EXECUTABLE}" -B -X utf8
                "${CMAKE_CURRENT_SOURCE_DIR}/../../samples/verify_samples.py"
                --cli "$<TARGET_FILE:zxi_strip>")
    endif()
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/bench/profile_stripe.cpp")
    option(ZXI_STRIP_PROFILE "Build the single-stripe development profiler" OFF)
    if(ZXI_STRIP_PROFILE)
        target_compile_definitions(zxi_strip_kernels PUBLIC ZXI_STRIP_PROFILE)
        add_executable(zxi_strip_profile bench/profile_stripe.cpp src/tiff.cpp)
        target_include_directories(zxi_strip_profile PRIVATE src)
        target_link_libraries(zxi_strip_profile PRIVATE zxi_strip_core zxi_strip_kernels)
        if(MINGW)
            target_link_options(zxi_strip_profile PRIVATE -municode)
        endif()
    endif()
endif()
