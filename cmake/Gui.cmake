# Desktop app: Dear ImGui + GLFW + OpenGL 3.
# Dependencies are downloaded at configure time. For offline builds point
# FETCHCONTENT_SOURCE_DIR_GLFW / FETCHCONTENT_SOURCE_DIR_IMGUI at local checkouts.

include(FetchContent)

set(DUX_IMGUI_TAG v1.92.5 CACHE STRING "Dear ImGui git tag")
set(DUX_GLFW_TAG 3.4 CACHE STRING "GLFW git tag")
option(DUX_GLFW_WAYLAND "Build GLFW with native Wayland support (Linux)" OFF)

set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_WAYLAND ${DUX_GLFW_WAYLAND} CACHE BOOL "" FORCE)

FetchContent_Declare(glfw
  GIT_REPOSITORY https://github.com/glfw/glfw.git
  GIT_TAG ${DUX_GLFW_TAG}
  GIT_SHALLOW TRUE)
FetchContent_Declare(imgui
  GIT_REPOSITORY https://github.com/ocornut/imgui.git
  GIT_TAG ${DUX_IMGUI_TAG}
  GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(glfw imgui)  # imgui has no CMakeLists: this only downloads it

find_package(OpenGL REQUIRED)

add_library(imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp
  ${imgui_SOURCE_DIR}/imgui_draw.cpp
  ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui SYSTEM PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_compile_definitions(imgui PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS)
target_link_libraries(imgui PUBLIC glfw OpenGL::GL)
if(APPLE)
  target_compile_definitions(imgui PUBLIC GL_SILENCE_DEPRECATION)
endif()

# ---- embedded fonts and window icons
set(_names font_ui_regular font_ui_bold font_display font_mono_regular font_mono_bold icon_32 icon_64 icon_128)
set(_files
  ${PROJECT_SOURCE_DIR}/assets/fonts/Inter-Regular.otf
  ${PROJECT_SOURCE_DIR}/assets/fonts/Inter-SemiBold.otf
  ${PROJECT_SOURCE_DIR}/assets/fonts/Montserrat-ExtraBold.ttf
  ${PROJECT_SOURCE_DIR}/assets/fonts/AnonymousPro-Regular.ttf
  ${PROJECT_SOURCE_DIR}/assets/fonts/AnonymousPro-Bold.ttf
  ${PROJECT_SOURCE_DIR}/assets/icons/icon_32.rgba
  ${PROJECT_SOURCE_DIR}/assets/icons/icon_64.rgba
  ${PROJECT_SOURCE_DIR}/assets/icons/icon_128.rgba)
string(REPLACE ";" "|" _names_arg "${_names}")
string(REPLACE ";" "|" _files_arg "${_files}")
set(_embedded ${CMAKE_CURRENT_BINARY_DIR}/generated/embedded_assets.cpp)
add_custom_command(
  OUTPUT ${_embedded}
  COMMAND ${CMAKE_COMMAND} "-DOUTPUT=${_embedded}" "-DNAMES=${_names_arg}" "-DFILES=${_files_arg}"
          -P ${PROJECT_SOURCE_DIR}/cmake/EmbedFiles.cmake
  DEPENDS ${_files} ${PROJECT_SOURCE_DIR}/cmake/EmbedFiles.cmake
  COMMENT "Embedding fonts and icons"
  VERBATIM)

# ---- the app
set(_gui_sources
  src/gui/main.cpp
  src/gui/app.cpp
  src/gui/theme.cpp
  src/gui/fonts.cpp
  src/gui/widgets.cpp
  src/gui/treemap_view.cpp
  src/gui/folder_picker.cpp
  src/gui/platform.cpp
  src/gui/settings.cpp
  src/gui/i18n.cpp
  ${_embedded})

if(WIN32)
  set(DUX_ICON_PATH ${PROJECT_SOURCE_DIR}/packaging/icons/dux.ico)
  configure_file(packaging/windows/dux.rc.in ${CMAKE_CURRENT_BINARY_DIR}/generated/dux.rc @ONLY)
  list(APPEND _gui_sources ${CMAKE_CURRENT_BINARY_DIR}/generated/dux.rc)
elseif(APPLE)
  set(_icns ${PROJECT_SOURCE_DIR}/packaging/icons/dux.icns)
  set_source_files_properties(${_icns} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
  list(APPEND _gui_sources ${_icns})
endif()

add_executable(dux-gui WIN32 MACOSX_BUNDLE ${_gui_sources})
target_include_directories(dux-gui PRIVATE src/gui)
target_link_libraries(dux-gui PRIVATE duxcore imgui)

if(MSVC)
  target_compile_options(dux-gui PRIVATE /W4 /utf-8)
  target_link_options(dux-gui PRIVATE /ENTRY:mainCRTStartup)
else()
  target_compile_options(dux-gui PRIVATE -Wall -Wextra)
endif()

if(WIN32)
  target_link_libraries(dux-gui PRIVATE shell32 ole32 uuid)
  set_target_properties(dux-gui PROPERTIES OUTPUT_NAME "Dux")
elseif(APPLE)
  set_target_properties(dux-gui PROPERTIES
    OUTPUT_NAME "Dux"
    MACOSX_BUNDLE_INFO_PLIST ${PROJECT_SOURCE_DIR}/packaging/macos/Info.plist.in
    MACOSX_BUNDLE_BUNDLE_NAME "Dux"
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.stykharev.dux"
    MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
    MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
    MACOSX_BUNDLE_ICON_FILE dux.icns
    MACOSX_BUNDLE_COPYRIGHT "© 2026 stykharev production")
endif()

if(APPLE)
  install(TARGETS dux-gui BUNDLE DESTINATION .)
elseif(WIN32)
  install(TARGETS dux-gui RUNTIME DESTINATION bin)
else()
  install(TARGETS dux-gui RUNTIME DESTINATION bin)
  install(FILES packaging/linux/dux.desktop DESTINATION share/applications)
  install(FILES packaging/icons/dux-256.png DESTINATION share/icons/hicolor/256x256/apps RENAME dux.png)
endif()
