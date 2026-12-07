cmake_minimum_required(VERSION 3.16)
project(TDOS CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(MSVC)
  add_compile_options(/utf-8)
endif()

file(GLOB TDOS_CORE_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/core/*.cpp)
add_library(tdos_core STATIC ${TDOS_CORE_SOURCES})
target_include_directories(tdos_core PUBLIC src)

enable_testing()
file(GLOB TDOS_TEST_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/tests/*.cpp)
add_executable(tdos_tests ${TDOS_TEST_SOURCES})
target_include_directories(tdos_tests PRIVATE src)
target_link_libraries(tdos_tests PRIVATE tdos_core)
add_test(NAME tdos_tests COMMAND tdos_tests)

# 評価表のツール（画面なしで CPU 同士を戦わせる）。ゲームには入れない。
find_package(Threads REQUIRED)
add_executable(tdos_arena tools/arena.cpp)
target_link_libraries(tdos_arena PRIVATE tdos_core Threads::Threads)

# 版の識別子。CI がコミット SHA を渡す。ローカルビルドは "dev"（更新確認をしない）。
set(TDOS_BUILD_ID "dev" CACHE STRING "Build identifier used by the updater")
# 開発版限定の機能（「開発」ウィンドウ）。正式版では OFF にする。
option(TDOS_DEV_FEATURES "Enable development-only features" ON)

if(WIN32)
  enable_language(RC)
  add_executable(tdos WIN32 src/win/app.rc src/win/main.cpp src/win/app.cpp src/win/render.cpp src/win/dialogs.cpp
      src/win/screens.cpp src/win/filter.cpp src/win/settings_dialog.cpp src/win/dev_dialog.cpp src/win/tabbed_dialog.cpp src/win/settings_io.cpp src/win/layout.cpp src/win/save_io.cpp
      src/win/display_mode.cpp src/win/topbar.cpp src/win/cheat_window.cpp src/win/squad_window.cpp src/win/updater.cpp src/win/bgm.cpp src/win/se.cpp)
  set_target_properties(tdos PROPERTIES OUTPUT_NAME TDOS-alpha)
  target_compile_definitions(tdos PRIVATE UNICODE _UNICODE TDOS_BUILD_ID="${TDOS_BUILD_ID}")
  if(TDOS_DEV_FEATURES)
    target_compile_definitions(tdos PRIVATE TDOS_DEV_FEATURES)
  endif()
  target_link_libraries(tdos PRIVATE tdos_core comctl32 winhttp bcrypt winmm)
  if(MSVC)
    target_link_options(tdos PRIVATE /ENTRY:wWinMainCRTStartup)
  else()
    target_link_options(tdos PRIVATE -municode)
  endif()
endif()
