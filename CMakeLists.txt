cmake_minimum_required(VERSION 3.28...3.30)

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)

project(${_name} VERSION ${_version})

option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" ON)
option(ENABLE_QT "Use Qt functionality" ON)
option(ENABLE_BUILD_LEGACY "Enable legacy build" ON)

include(compilerconfig)
include(defaults)
include(helpers)

add_library(${CMAKE_PROJECT_NAME} MODULE)

find_package(libobs REQUIRED)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::libobs)

if(ENABLE_FRONTEND_API)
  find_package(obs-frontend-api REQUIRED)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE OBS::obs-frontend-api)
endif()

if(ENABLE_QT)
  find_package(Qt6 COMPONENTS Widgets Core Network Svg)
  target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE Qt6::Core Qt6::Widgets Qt6::Network Qt6::Svg)
  target_compile_options(
    ${CMAKE_PROJECT_NAME}
    PRIVATE $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-quoted-include-in-framework-header -Wno-comma>
  )
  set_target_properties(
    ${CMAKE_PROJECT_NAME}
    PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON
  )
  if(APPLE)
    # The bundled Qt links the AGL framework, which the macOS 26 SDK no longer ships
    set_target_properties(WrapOpenGL::WrapOpenGL PROPERTIES INTERFACE_LINK_LIBRARIES "-framework OpenGL")
    # Xcode's script environment has conflicting deployment targets, which breaks AUTOMOC's compiler predefines call
    list(APPEND CMAKE_CXX_COMPILER_PREDEFINES_COMMAND -mmacosx-version-min=${CMAKE_OSX_DEPLOYMENT_TARGET})
  endif()
endif()

# SDL3 (joystick subsystem only) is built from source and linked statically
include(FetchContent)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(SDL_SHARED OFF)
set(SDL_STATIC ON)
set(SDL_TEST_LIBRARY OFF)
set(SDL_UNIX_CONSOLE_BUILD ON)
# readelf rejects the .note.dlopen section, which breaks CPack's deb packaging
set(SDL_DLOPEN_NOTES OFF)
foreach(
  _subsystem
  AUDIO
  VIDEO
  GPU
  RENDER
  CAMERA
  SENSOR
  POWER
  DIALOG
  TRAY
)
  set(SDL_${_subsystem} OFF)
endforeach()
set(_warning_as_error ${CMAKE_COMPILE_WARNING_AS_ERROR})
set(CMAKE_COMPILE_WARNING_AS_ERROR OFF)
FetchContent_Declare(
  SDL3
  GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
  GIT_TAG release-3.4.22
  GIT_SHALLOW ON
  EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable(SDL3)
set(CMAKE_COMPILE_WARNING_AS_ERROR ${_warning_as_error})
# Xcode applies the project-wide warning settings to SDL as well
set_target_properties(SDL3-static PROPERTIES XCODE_ATTRIBUTE_GCC_TREAT_WARNINGS_AS_ERRORS NO)
target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE SDL3::SDL3-static)

target_sources(
  ${CMAKE_PROJECT_NAME}
  PRIVATE
    src/drone.cpp
    src/drone.hpp
    src/ui.hpp
    src/dock.cpp
    src/settings.cpp
    src/settings.hpp
    src/settings-cameras.cpp
    src/settings-controller.cpp
    src/settings-scenes.cpp
    src/joystick.cpp
    src/visca.cpp
    src/onvif.cpp
    src/drone.qrc
)

set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})
