# This Source Code Form is subject to the terms of the Mozilla Public
# License, v. 2.0. If a copy of the MPL was not distributed with this
# file, You can obtain one at https://mozilla.org/MPL/2.0/.
if(AUROREENGINE_BACKEND STREQUAL "VULKAN")
    find_package(Vulkan REQUIRED COMPONENTS glslangValidator)
else()
    find_package(Vulkan QUIET COMPONENTS glslangValidator)
endif()

if(DEFINED Vulkan_GLSLANG_VALIDATOR_EXECUTABLE)
    set(GLSLang_Validator "${Vulkan_GLSLANG_VALIDATOR_EXECUTABLE}")
elseif(TARGET Vulkan::glslangValidator)
    set(GLSLang_Validator Vulkan::glslangValidator)
else()
    find_program(GLSLang_Validator glslangValidator HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin" REQUIRED)
endif()
set(AUROREENGINE_GLSLANG_VALIDATOR "${GLSLang_Validator}" CACHE STRING "glslangValidator command used by auroreengine_add_shader" FORCE)

# Single-source shaders: every shader is written once as Vulkan GLSL 450 and
# compiled to SPIR-V. The GLES 3.2 backend also needs ESSL 320, which
# SPIRV-Cross derives from that SPIR-V (push constants become a uniform
# block); each result is compiled again as ESSL 320 so a shader the GLES
# backend cannot run fails the build. AUROREENGINE_GLES_SHADERS checks this
# on Vulkan builds too.
if(AUROREENGINE_BACKEND STREQUAL "GLES32")
    set(_aurore_gles_default ON)
else()
    set(_aurore_gles_default OFF)
endif()
option(AUROREENGINE_GLES_SHADERS "Also emit and validate ESSL 320 for every shader" ${_aurore_gles_default})
if(AUROREENGINE_GLES_SHADERS)
    get_filename_component(_aurore_glslang_dir "${AUROREENGINE_GLSLANG_VALIDATOR}" DIRECTORY)
    find_program(AUROREENGINE_SPIRV_CROSS spirv-cross HINTS "${_aurore_glslang_dir}" "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin" REQUIRED)
    # Y orientation (flip or not) is the backend's choice and is not baked in.
    set(AUROREENGINE_GLES_SHADER_FLAGS --es --version 320 --glsl-emit-push-constant-as-ubo --fixup-clipspace
        CACHE STRING "SPIRV-Cross options for the ESSL 320 shaders")
endif()

function(${PROJECT_NAME}_add_shader TARGET SHADER)
    set(output ${CMAKE_CURRENT_BINARY_DIR}/${SHADER}.spv)
    get_filename_component(output_dir "${output}" DIRECTORY)

    add_custom_command(
        OUTPUT ${output}
        COMMAND ${CMAKE_COMMAND} -E make_directory "${output_dir}"
        COMMAND ${AUROREENGINE_GLSLANG_VALIDATOR} -V -o "${output}" "${CMAKE_CURRENT_SOURCE_DIR}/${SHADER}"
        DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${SHADER}"
        VERBATIM)

    set_source_files_properties(${output} PROPERTIES GENERATED TRUE)
    target_sources(${TARGET} PRIVATE ${output})

    if(AUROREENGINE_GLES_SHADERS)
        set(gles ${CMAKE_CURRENT_BINARY_DIR}/${SHADER}.gles.glsl)
        get_filename_component(stage "${SHADER}" LAST_EXT)
        string(SUBSTRING "${stage}" 1 -1 stage)
        add_custom_command(
            OUTPUT ${gles}
            COMMAND ${AUROREENGINE_SPIRV_CROSS} "${output}" ${AUROREENGINE_GLES_SHADER_FLAGS} --output "${gles}"
            COMMAND ${AUROREENGINE_GLSLANG_VALIDATOR} -S ${stage} "${gles}"
            DEPENDS ${output}
            COMMENT "ESSL 320 ${SHADER}"
            VERBATIM)
        set_source_files_properties(${gles} PROPERTIES GENERATED TRUE HEADER_FILE_ONLY TRUE)
        target_sources(${TARGET} PRIVATE ${gles})
    endif()

    set(blob ${CMAKE_CURRENT_BINARY_DIR}/${SHADER}.blob)
    if(AUROREENGINE_BACKEND STREQUAL "GLES32")
        set(blob_src ${gles})
    else()
        set(blob_src ${output})
    endif()
    add_custom_command(
        OUTPUT ${blob}
        COMMAND ${CMAKE_COMMAND} -E copy "${blob_src}" "${blob}"
        DEPENDS ${blob_src}
        VERBATIM)
    set_source_files_properties(${blob} PROPERTIES GENERATED TRUE HEADER_FILE_ONLY TRUE)
    target_sources(${TARGET} PRIVATE ${blob})
endfunction(${PROJECT_NAME}_add_shader)
