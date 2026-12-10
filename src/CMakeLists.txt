# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
set(SOURCES
  frame_pacer.cpp
  phase.cpp
  resource_loader.cpp
  shaders.cpp
)
if(AUROREENGINE_BACKEND STREQUAL "VULKAN")
  list(APPEND SOURCES implementations.cpp)
else()
  list(APPEND SOURCES rhi/gles_loader.cpp)
  set_source_files_properties(rhi/gles_loader.cpp PROPERTIES CXX_SCAN_FOR_MODULES OFF)
endif()
set(MODULE_SOURCES
  auroreengine.cppm

  debug.cppm
  gui_renderer.cppm
  input.cppm
  model.cppm
  phase.cppm
  resource_loader.cppm
  rhi/types.cppm
  rhi/rhi.cppm
  services/backdrop_blur.cppm
  services/one_shot_player.cppm
  services/texture_cache.cppm
  services/video_surface.cppm
  shaders.cppm
  texture.cppm
  utils.cppm
  window.cppm

  components/font_renderer.cppm
  components/image_renderer.cppm
  components/simple_renderer.cppm
)

# The v2 substrate deliberately remains an ordinary, backend-neutral C++
# library. It can be consumed and tested without Vulkan, SDL, modules, or
# generated shaders while the existing renderer is migrated incrementally.
add_library(aurore_core_v2 STATIC
  v2/core/time.cpp
)
add_library(Aurore::Core ALIAS aurore_core_v2)
target_compile_features(aurore_core_v2 PUBLIC cxx_std_23)
target_include_directories(aurore_core_v2
  PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:include>
)
set_target_properties(aurore_core_v2 PROPERTIES CXX_SCAN_FOR_MODULES OFF)

add_library(auroreengine ${SOURCES})
if(WIN32 AND CMAKE_CXX_COMPILER_ID MATCHES "Clang" AND
   AUROREENGINE_STABLE_CLANG_MODULE_OPTIMIZATION)
  # Clang 22's Windows frontend intermittently crashes in the O3 inliner on
  # standard-library-heavy module interface units; O2 stays stable and fast.
  target_compile_options(auroreengine PRIVATE $<$<CONFIG:Release>:-O2>)
endif()
target_sources(auroreengine PUBLIC
  FILE_SET CXX_MODULES
  BASE_DIRS ${CMAKE_CURRENT_SOURCE_DIR}
  FILES ${MODULE_SOURCES}
)
target_link_libraries(auroreengine PUBLIC
  ${PROJECT_NAME}_glmModule
  ${PROJECT_NAME}_sdl2Module
  ${PROJECT_NAME}_spdlogModule
)
if(AUROREENGINE_BACKEND STREQUAL "VULKAN")
  target_link_libraries(auroreengine PUBLIC
    ${PROJECT_NAME}_VulkanHppModule
    ${PROJECT_NAME}_vmaModule
  )
elseif(UNIX)
  target_link_libraries(auroreengine PRIVATE ${CMAKE_DL_LIBS})
endif()
target_link_libraries(auroreengine PUBLIC Freetype::Freetype)
# Header-only aurore/ contracts (audio, input) that engine services implement.
target_link_libraries(auroreengine PUBLIC Aurore::Core)

target_compile_definitions(auroreengine PUBLIC AUROREENGINE_BACKEND_${AUROREENGINE_BACKEND}=1)

add_dependencies(auroreengine ${PROJECT_NAME}_shaders)
target_compile_options(auroreengine PRIVATE --embed-dir=${CMAKE_CURRENT_BINARY_DIR}/../)

add_library(auroreengine::auroreengine ALIAS auroreengine)

# Optional HarfBuzz shaping support (robust across CONFIG and pkg-config installs)
set(AUROREENGINE_USE_HB OFF)

# Try CMake config package first
find_package(HarfBuzz CONFIG QUIET)
if(HarfBuzz_FOUND)
  if(TARGET HarfBuzz::harfbuzz)
    target_link_libraries(auroreengine PUBLIC HarfBuzz::harfbuzz)
    set(AUROREENGINE_USE_HB ON)
  elseif(TARGET harfbuzz::harfbuzz)
    target_link_libraries(auroreengine PUBLIC harfbuzz::harfbuzz)
    set(AUROREENGINE_USE_HB ON)
  elseif(DEFINED HarfBuzz_LIBRARIES)
    target_link_libraries(auroreengine PUBLIC ${HarfBuzz_LIBRARIES})
    if(DEFINED HarfBuzz_INCLUDE_DIRS)
      target_include_directories(auroreengine PUBLIC ${HarfBuzz_INCLUDE_DIRS})
    endif()
    set(AUROREENGINE_USE_HB ON)
  endif()
endif()

# Fallback to pkg-config if no CMake config with targets
if(NOT AUROREENGINE_USE_HB)
  find_package(PkgConfig QUIET)
  if(PKG_CONFIG_FOUND)
    pkg_check_modules(PC_HB QUIET harfbuzz)
    if(PC_HB_FOUND)
      target_include_directories(auroreengine PUBLIC ${PC_HB_INCLUDE_DIRS})
      target_link_libraries(auroreengine PUBLIC ${PC_HB_LINK_LIBRARIES} ${PC_HB_LIBRARIES})
      set(AUROREENGINE_USE_HB ON)
    endif()
  endif()
endif()

if(AUROREENGINE_USE_HB)
  target_compile_definitions(auroreengine PUBLIC AUROREENGINE_USE_HARFBUZZ=1)
  message(STATUS "auroreengine: HarfBuzz found — shaping enabled")
else()
  message(STATUS "auroreengine: HarfBuzz not found — shaping disabled")
endif()
