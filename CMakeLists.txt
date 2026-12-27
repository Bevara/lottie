cmake_minimum_required(VERSION 3.7)
project(Filters)

include(filters.cmake)

add_definitions(-fpic)

SET(LOTTIE_SRC
        ${CMAKE_CURRENT_SOURCE_DIR}/dec_lottie.c
        ${CMAKE_CURRENT_SOURCE_DIR}/lottie_play.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/lottie_file.c
        ${CMAKE_CURRENT_SOURCE_DIR}/lottie_stubs.c
)

# ThorVG 1.1.4, its software renderer and its Lottie, PNG and JPEG loaders only
# (third_parties/build_thirdparties.sh). It uses neither exceptions nor type
# information, and next to nothing of the C++ library.
SET(LOTTIE_LIBS
        ${CMAKE_CURRENT_SOURCE_DIR}/lib/libthorvg.a
)

SET(LOTTIE_INC
        ${CMAKE_CURRENT_SOURCE_DIR}/include
        ${CMAKE_CURRENT_SOURCE_DIR}/include/thorvg
)

set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/lottie_play.cpp
        PROPERTIES COMPILE_FLAGS "-std=c++14 -O2 -fno-exceptions -fno-rtti -fvisibility=hidden -DTVG_STATIC")
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/lottie_file.c PROPERTIES COMPILE_FLAGS "-O2 -fvisibility=hidden")
set_source_files_properties(${CMAKE_CURRENT_SOURCE_DIR}/lottie_stubs.c PROPERTIES COMPILE_FLAGS "-fno-builtin")

add_filter(lottie
        "${LOTTIE_SRC}"
        "${LOTTIE_LIBS}"
        []
        ""
        "${LOTTIE_INC}"
        ""
        "1")
