cmake_minimum_required(VERSION 3.27)
project(intro_supplex)

file(GLOB introSrc "src/*.c")
add_executable(introsupplex ${introSrc})
add_compile_definitions(WINDOWWIDTH=1280 WINDOWHEIGHT=1024 FIXED_RESOLUTION USE_MOUSE TITLE="Supplex Intro")

set (AS_USE_FTPLAY ON CACHE BOOL "FastPlay" FORCE)
set (AS_USE_CFLOD OFF CACHE BOOL "CPlay" FORCE)

if (AS_USE_CFLOD)
    target_link_libraries(introsupplex PRIVATE ifwlib modplayer)
else()
    target_link_libraries(introsupplex PRIVATE ifwlib)
endif()

target_compile_options(introsupplex PRIVATE -m32 $<$<CONFIG:Debug>:-DDEBUG>)
target_link_options(introsupplex PRIVATE -m32)
target_include_directories(introsupplex PUBLIC ${CMAKE_BINARY_DIR})

add_subdirectory(leinwand)
