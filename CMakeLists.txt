cmake_minimum_required(VERSION 3.25)

file(STRINGS VERSION COLOR_LENS_VERSION LIMIT_COUNT 1)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS VERSION)
project(ColorLens VERSION ${COLOR_LENS_VERSION} LANGUAGES CXX RC)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "Color Lens is built for x64 only. Use build.bat, or an x64 developer prompt and an empty build folder.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${PROJECT_SOURCE_DIR}/bin)

add_compile_options(
  $<$<COMPILE_LANGUAGE:CXX>:/W4>
  $<$<COMPILE_LANGUAGE:CXX>:/external:anglebrackets>
  $<$<COMPILE_LANGUAGE:CXX>:/external:W0>
  $<$<COMPILE_LANGUAGE:CXX>:/permissive->
  $<$<COMPILE_LANGUAGE:CXX>:/utf-8>
  $<$<COMPILE_LANGUAGE:CXX>:/EHsc>)
# C++/WinRT would write the full paths of the source files into the programs.
add_compile_definitions(UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN WINRT_NO_SOURCE_LOCATION)

# Everything that both programs use.
add_library(common STATIC
  src/color/color_pair.cpp
  src/color/filter.cpp
  src/color/vision.cpp
  src/core/files.cpp
  src/core/gui_channel.cpp
  src/core/options.cpp
  src/core/text.cpp
  src/core/windows_list.cpp
  src/image/codec.cpp
  src/image/resize.cpp
  src/image/sheet.cpp
  src/overlay/capture.cpp)
target_include_directories(common PUBLIC src)
target_link_libraries(common PUBLIC windowsapp d3d11 dxgi dwmapi windowscodecs shell32 user32 gdi32 ole32)

configure_file(src/version.rc.in version.rc @ONLY)

add_executable(ColorLensCli
  src/cli/commands.cpp
  src/cli/gui_client.cpp
  src/cli/main.cpp
  src/app.manifest
  ${PROJECT_BINARY_DIR}/version.rc)
target_compile_definitions(ColorLensCli PRIVATE $<$<COMPILE_LANGUAGE:CXX>:COLOR_LENS_VERSION="${PROJECT_VERSION}">)
target_link_libraries(ColorLensCli PRIVATE common)

add_executable(ColorLens WIN32
  src/gui/app.cpp
  src/gui/command.cpp
  src/gui/layout.cpp
  src/gui/main.cpp
  src/gui/settings.cpp
  src/gui/sheet_files.cpp
  src/gui/view.cpp
  src/overlay/lens_renderer.cpp
  src/overlay/screen_lens.cpp
  src/overlay/target_watcher.cpp
  src/overlay/window_lens.cpp
  src/gui/app.rc
  src/app.manifest
  ${PROJECT_BINARY_DIR}/version.rc)
target_include_directories(ColorLens PRIVATE src)
target_link_libraries(ColorLens PRIVATE common comctl32 comdlg32 d3dcompiler dcomp magnification oleacc uxtheme)
