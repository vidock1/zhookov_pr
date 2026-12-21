cmake_minimum_required(VERSION 3.24)
project(tetris_retro LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Оконная версия на SDL2 нужна для Web; на настольных ОС она необязательна.
if(EMSCRIPTEN)
  set(TETRIS_SDL_DEFAULT ON)
else()
  set(TETRIS_SDL_DEFAULT OFF)
endif()
option(TETRIS_BUILD_SDL "Собирать оконную версию (tetris_sdl, SDL2)" ${TETRIS_SDL_DEFAULT})
option(TETRIS_BUILD_TESTS "Собирать тесты" ON)
option(TETRIS_SYSTEM_LUA "Использовать Lua из системы вместо скачивания" OFF)

include(FetchContent)

# ---------------------------------------------------------------- Lua
# Скачивается и собирается автоматически, ставить ничего не нужно.
if(TETRIS_SYSTEM_LUA)
  find_package(Lua REQUIRED)
  add_library(lua_lib INTERFACE)
  target_include_directories(lua_lib INTERFACE ${LUA_INCLUDE_DIR})
  target_link_libraries(lua_lib INTERFACE ${LUA_LIBRARIES})
else()
  FetchContent_Declare(lua_src
    URL https://www.lua.org/ftp/lua-5.4.7.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
  FetchContent_MakeAvailable(lua_src)

  file(GLOB LUA_SOURCES "${lua_src_SOURCE_DIR}/src/*.c")
  list(REMOVE_ITEM LUA_SOURCES
    "${lua_src_SOURCE_DIR}/src/lua.c"
    "${lua_src_SOURCE_DIR}/src/luac.c")
  add_library(lua_lib STATIC ${LUA_SOURCES})
  target_include_directories(lua_lib PUBLIC "${lua_src_SOURCE_DIR}/src")
  target_compile_definitions(lua_lib PRIVATE _CRT_SECURE_NO_WARNINGS)
  if(UNIX)
    target_link_libraries(lua_lib PUBLIC m)
  endif()
endif()

# ------------------------------------------- Встраивание logic/tetris.lua
# Скрипт превращается в массив байт в заголовке tetris_lua.h, поэтому игре
# не нужны внешние файлы (одинаково работает на Windows, Linux и в вебе).
set(LOGIC_FILE "${CMAKE_CURRENT_SOURCE_DIR}/logic/tetris.lua")
file(READ "${LOGIC_FILE}" LUA_HEX HEX)
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," LUA_BYTES "${LUA_HEX}")
file(CONFIGURE
  OUTPUT "${CMAKE_BINARY_DIR}/generated/tetris_lua.h"
  CONTENT "static const unsigned char kTetrisLua[] = {${LUA_BYTES}0x00};\n")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${LOGIC_FILE}")

# ------------------------------------------------ Ядро (без SDL) и игра
add_library(tetris_core STATIC src/game.cpp)
target_include_directories(tetris_core PUBLIC src "${CMAKE_BINARY_DIR}/generated")
target_link_libraries(tetris_core PUBLIC lua_lib)
set(TETRIS_TARGETS tetris_core)

# Терминальная версия: основная, без внешних библиотек.
if(NOT EMSCRIPTEN)
  add_executable(tetris src/term_main.cpp)
  target_link_libraries(tetris PRIVATE tetris_core)
  list(APPEND TETRIS_TARGETS tetris)
endif()

# Оконная версия (SDL2): для Web и по желанию на настольных ОС.
if(TETRIS_BUILD_SDL)
  add_executable(tetris_sdl src/main.cpp)
  target_link_libraries(tetris_sdl PRIVATE tetris_core)
  list(APPEND TETRIS_TARGETS tetris_sdl)

  if(EMSCRIPTEN)
    # SDL2 входит в состав Emscripten
    target_compile_options(tetris_sdl PRIVATE -sUSE_SDL=2)
    target_link_options(tetris_sdl PRIVATE -sUSE_SDL=2)
    set_target_properties(tetris_sdl PROPERTIES SUFFIX ".html")
  elseif(WIN32)
    # Windows: SDL2 скачивается и собирается вместе с проектом.
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST OFF CACHE BOOL "" FORCE)
    set(SDL2_DISABLE_INSTALL ON CACHE BOOL "" FORCE)
    FetchContent_Declare(sdl2_src
      URL https://github.com/libsdl-org/SDL/releases/download/release-2.30.9/SDL2-2.30.9.tar.gz
      DOWNLOAD_EXTRACT_TIMESTAMP TRUE)
    FetchContent_MakeAvailable(sdl2_src)
    target_link_libraries(tetris_sdl PRIVATE SDL2main SDL2-static)
  else()
    # Linux и другие Unix: SDL2 из системы (libsdl2-dev)
    find_package(SDL2 CONFIG REQUIRED)
    target_link_libraries(tetris_sdl PRIVATE
      $<TARGET_NAME_IF_EXISTS:SDL2::SDL2main>
      $<IF:$<TARGET_EXISTS:SDL2::SDL2>,SDL2::SDL2,SDL2::SDL2-static>)
  endif()
endif()

# ------------------------------------------------------------- Тесты
if(TETRIS_BUILD_TESTS AND NOT EMSCRIPTEN)
  enable_testing()
  foreach(test_name unit_tests property_tests)
    add_executable(${test_name} tests/${test_name}.cpp)
    target_link_libraries(${test_name} PRIVATE tetris_core)
    add_test(NAME ${test_name} COMMAND ${test_name})
    list(APPEND TETRIS_TARGETS ${test_name})
  endforeach()
endif()

# ------------------------------------------- Предупреждения компилятора
foreach(target ${TETRIS_TARGETS})
  if(MSVC)
    target_compile_options(${target} PRIVATE /W4 /utf-8)
  else()
    target_compile_options(${target} PRIVATE -Wall -Wextra)
  endif()
endforeach()
