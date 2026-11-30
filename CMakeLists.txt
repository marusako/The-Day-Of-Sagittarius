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

if(WIN32)
  add_executable(tdos WIN32 src/win/main.cpp src/win/app.cpp src/win/render.cpp src/win/dialogs.cpp
      src/win/screens.cpp src/win/settings_dialog.cpp src/win/settings_io.cpp src/win/layout.cpp src/win/save_io.cpp
      src/win/display_mode.cpp src/win/topbar.cpp src/win/cheat_window.cpp)
  target_compile_definitions(tdos PRIVATE UNICODE _UNICODE)
  target_link_libraries(tdos PRIVATE tdos_core comctl32 shell32)
  if(MSVC)
    target_link_options(tdos PRIVATE /ENTRY:wWinMainCRTStartup)
  else()
    target_link_options(tdos PRIVATE -municode)
  endif()
endif()
