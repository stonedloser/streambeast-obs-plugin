cmake_minimum_required(VERSION 3.28...3.30)

option(BUILD_PLUGIN "Build the OBS plugin module" ON)
option(BUILD_TESTS "Build standalone core unit tests" OFF)

if(BUILD_PLUGIN)
  include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/common/bootstrap.cmake" NO_POLICY_SCOPE)
  project(${_name} VERSION ${_version})
else()
  project(streambeast-srt-switcher-tests VERSION 1.3.0 LANGUAGES CXX)
endif()

option(ENABLE_FRONTEND_API "Use obs-frontend-api for UI functionality" ON)
option(ENABLE_QT "Use Qt functionality" ON)

if(BUILD_TESTS)
  enable_testing()
  add_executable(
    test_switcher_core
    tests/test_switcher_core.cpp
    src/switcher-core.cpp
    src/clip-player.cpp
    src/obs-remote-core.cpp
  )
  target_include_directories(test_switcher_core PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/src")
  target_compile_features(test_switcher_core PRIVATE cxx_std_17)
  if(MSVC)
    target_compile_options(test_switcher_core PRIVATE /W4 /WX)
  else()
    target_compile_options(test_switcher_core PRIVATE -Wall -Wextra -Werror)
  endif()
  add_test(NAME test_switcher_core COMMAND test_switcher_core)
endif()

if(BUILD_PLUGIN)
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
    find_package(Qt6 REQUIRED COMPONENTS Widgets Core Network)
    target_link_libraries(${CMAKE_PROJECT_NAME} PRIVATE Qt6::Core Qt6::Widgets Qt6::Network)
    target_compile_options(
      ${CMAKE_PROJECT_NAME}
      PRIVATE $<$<C_COMPILER_ID:Clang,AppleClang>:-Wno-quoted-include-in-framework-header -Wno-comma>
    )
    set_target_properties(
      ${CMAKE_PROJECT_NAME}
      PROPERTIES AUTOMOC ON AUTOUIC ON AUTORCC ON
    )
  endif()

  target_sources(
    ${CMAKE_PROJECT_NAME}
    PRIVATE
      src/plugin-main.cpp
      src/brand-theme.hpp
      src/switcher-core.cpp
      src/switcher-core.hpp
      src/clip-player.cpp
      src/clip-player.hpp
      src/obs-remote-core.cpp
      src/obs-remote-core.hpp
      src/obs-remote-client.cpp
      src/obs-remote-client.hpp
      src/streambeast-api.cpp
      src/streambeast-api.hpp
      src/streambeast-auth.cpp
      src/streambeast-auth.hpp
      src/setup-wizard.cpp
      src/setup-wizard.hpp
      src/qr-code-widget.cpp
      src/qr-code-widget.hpp
      src/third_party/qrcodegen/qrcodegen.cpp
      src/third_party/qrcodegen/qrcodegen.hpp
      src/switcher-dock.cpp
      src/switcher-dock.hpp
      src/resources.qrc
  )

  set_target_properties_plugin(${CMAKE_PROJECT_NAME} PROPERTIES OUTPUT_NAME ${_name})
endif()
