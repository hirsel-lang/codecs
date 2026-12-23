cmake_minimum_required(VERSION 3.24)
project(heic_helper LANGUAGES C CXX)
include(ExternalProject)

set(prefix "${CMAKE_BINARY_DIR}/native")
if(APPLE)
    set(native_rpath "@loader_path")
    set(CMAKE_BUILD_RPATH "@loader_path/native/lib")
else()
    set(native_rpath "$ORIGIN")
endif()
set(common
    -DCMAKE_BUILD_TYPE=Release
    -DCMAKE_INSTALL_PREFIX=${prefix}
    -DCMAKE_INSTALL_LIBDIR=lib
    -DBUILD_SHARED_LIBS=ON)

if(CMAKE_CROSSCOMPILING)
    list(APPEND common
        -DCMAKE_SYSTEM_NAME=${CMAKE_SYSTEM_NAME}
        -DCMAKE_SYSTEM_PROCESSOR=${CMAKE_SYSTEM_PROCESSOR}
        -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
        -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER})
endif()

ExternalProject_Add(de265
    URL https://github.com/strukturag/libde265/releases/download/v1.1.3/libde265-1.1.3.tar.gz
    URL_HASH SHA256=554228bd17788c99a7e63b37ab5634722190e6e2bf60c1dcb01cef328e133905
    TLS_VERIFY ON
    CMAKE_ARGS ${common}
        -DENABLE_DECODER=OFF -DENABLE_ENCODER=OFF -DENABLE_SDL=OFF
    BUILD_BYPRODUCTS ${prefix}/lib/libde265${CMAKE_SHARED_LIBRARY_SUFFIX})

ExternalProject_Add(heif
    DEPENDS de265
    URL https://github.com/strukturag/libheif/releases/download/v1.23.7/libheif-1.23.7.tar.gz
    URL_HASH SHA256=f7483e818503ea6224c8863e4a56ac02c7089021a98472c811c12aa19faf2475
    TLS_VERIFY ON
    CMAKE_ARGS ${common}
        -DCMAKE_INSTALL_RPATH=${native_rpath}
        -DLIBDE265_INCLUDE_DIR=${prefix}/include
        -DLIBDE265_LIBRARY=${prefix}/lib/libde265${CMAKE_SHARED_LIBRARY_SUFFIX}
        -DWITH_LIBDE265=ON -DWITH_LIBDE265_PLUGIN=OFF
        -DENABLE_PLUGIN_LOADING=OFF -DENABLE_PARALLEL_TILE_DECODING=OFF
        -DWITH_X265=OFF -DWITH_X264=OFF -DWITH_OpenH264_DECODER=OFF
        -DWITH_AOM_DECODER=OFF -DWITH_AOM_ENCODER=OFF -DWITH_LIBSHARPYUV=OFF
        -DWITH_EXAMPLES=OFF -DWITH_GDK_PIXBUF=OFF
        -DBUILD_DOCUMENTATION=OFF -DBUILD_TESTING=OFF
    BUILD_BYPRODUCTS ${prefix}/lib/libheif${CMAKE_SHARED_LIBRARY_SUFFIX})

add_library(primary OBJECT primary.cpp)
add_dependencies(primary heif)
target_compile_features(primary PUBLIC cxx_std_20)
target_include_directories(primary SYSTEM PUBLIC "${prefix}/include")
target_link_libraries(primary PUBLIC "${prefix}/lib/libheif${CMAKE_SHARED_LIBRARY_SUFFIX}" "${prefix}/lib/libde265${CMAKE_SHARED_LIBRARY_SUFFIX}")

add_executable(heic worker.cpp)
target_link_libraries(heic PRIVATE primary)
set_target_properties(heic PROPERTIES BUILD_RPATH_USE_ORIGIN TRUE)

include(CTest)
if(BUILD_TESTING)
    add_executable(check_primary tests/check_primary.cpp)
    target_link_libraries(check_primary PRIVATE primary)
    set_target_properties(check_primary PROPERTIES BUILD_RPATH_USE_ORIGIN TRUE)
    add_test(NAME primary_samples COMMAND check_primary
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/ramp.heic"
        "${CMAKE_CURRENT_SOURCE_DIR}/tests/ramp.yuv" 64 64)
    add_executable(session_fixture tests/session_fixture.cpp)
    target_compile_features(session_fixture PRIVATE cxx_std_20)
    add_executable(check_frames tests/check_frames.cpp)
    target_compile_features(check_frames PRIVATE cxx_std_20)
    add_test(NAME worker_frames COMMAND check_frames "${CMAKE_CURRENT_SOURCE_DIR}/tests"
        ${CMAKE_CROSSCOMPILING_EMULATOR} "$<TARGET_FILE:heic>")
    set_tests_properties(worker_frames PROPERTIES TIMEOUT 30)
endif()
