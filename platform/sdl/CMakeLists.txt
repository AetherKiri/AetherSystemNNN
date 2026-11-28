cmake_minimum_required(VERSION 3.16)
project(emberfall_sdl LANGUAGES C CXX)

if(NOT TARGET emberfall-scene)
    add_subdirectory(../scene scene EXCLUDE_FROM_ALL)
endif()
find_package(SDL2 CONFIG REQUIRED)
find_package(SDL2_ttf CONFIG REQUIRED)
find_package(Iconv REQUIRED)
add_library(emberfall-sdl STATIC src/dialogue_text.cpp src/buttons.cpp src/presentation.cpp src/settings.cpp src/startup.cpp src/system_menu.cpp src/story_pages.cpp src/text.cpp)
target_compile_features(emberfall-sdl PUBLIC cxx_std_17)
target_include_directories(emberfall-sdl PUBLIC include)
target_link_libraries(emberfall-sdl PUBLIC emberfall-scene
    $<IF:$<TARGET_EXISTS:SDL2::SDL2>,SDL2::SDL2,SDL2::SDL2-static>
    $<IF:$<TARGET_EXISTS:SDL2_ttf::SDL2_ttf>,SDL2_ttf::SDL2_ttf,SDL2_ttf::SDL2_ttf-static>
    PRIVATE Iconv::Iconv)
set_target_properties(emberfall-sdl PROPERTIES POSITION_INDEPENDENT_CODE ON)
