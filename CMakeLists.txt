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
# 版のチャンネル。alpha = 開発中の版（push のたび自動更新）、beta = 友達向けの release（.github/workflows/release.yml が指定する）。
set(TDOS_CHANNEL "alpha" CACHE STRING "Release channel: alpha or beta")

if(WIN32)
  enable_language(RC)
  # アイコンは版のチャンネルごと（右下のバッジ α / β）。リソースファイルは CMake が作る。
  if(TDOS_CHANNEL STREQUAL "beta")
    set(TDOS_ICON_PATH "${CMAKE_SOURCE_DIR}/assets/app-beta.ico")
  else()
    set(TDOS_ICON_PATH "${CMAKE_SOURCE_DIR}/assets/app-alpha.ico")
  endif()
  configure_file(src/win/app.rc.in ${CMAKE_BINARY_DIR}/app.rc @ONLY)
  add_executable(tdos WIN32 ${CMAKE_BINARY_DIR}/app.rc src/win/main.cpp src/win/app.cpp src/win/render.cpp src/win/dialogs.cpp
      src/win/screens.cpp src/win/filter.cpp src/win/settings_dialog.cpp src/win/dev_dialog.cpp src/win/tabbed_dialog.cpp src/win/settings_io.cpp src/win/layout.cpp src/win/save_io.cpp
      src/win/display_mode.cpp src/win/topbar.cpp src/win/cheat_window.cpp src/win/squad_window.cpp src/win/updater.cpp src/win/bgm.cpp src/win/se.cpp src/win/net.cpp src/win/ice.cpp src/win/record_io.cpp src/win/replay_io.cpp src/win/chat_window.cpp)
  if(TDOS_CHANNEL STREQUAL "beta")
    set_target_properties(tdos PROPERTIES OUTPUT_NAME TDOS)
    target_compile_definitions(tdos PRIVATE TDOS_CHANNEL_BETA)
  else()
    set_target_properties(tdos PROPERTIES OUTPUT_NAME TDOS-alpha)
  endif()
  target_compile_definitions(tdos PRIVATE UNICODE _UNICODE TDOS_BUILD_ID="${TDOS_BUILD_ID}")
  if(TDOS_DEV_FEATURES)
    target_compile_definitions(tdos PRIVATE TDOS_DEV_FEATURES)
  endif()
  add_subdirectory(third_party/libjuice)  # ICE（かんたん接続）。ゲーム本体にだけリンクする
  target_link_libraries(tdos PRIVATE tdos_core juice comctl32 winhttp bcrypt winmm shell32 ws2_32 iphlpapi)
  if(MSVC)
    target_link_options(tdos PRIVATE /ENTRY:wWinMainCRTStartup)
  else()
    target_link_options(tdos PRIVATE -municode)
  endif()
endif()
