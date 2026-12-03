cmake_minimum_required(VERSION 3.25)
project(CoD3Port
    VERSION 0.1.0
    LANGUAGES CXX
    DESCRIPTION "Native Windows 10 Port of Call of Duty 3 (PS2)"
)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

cmake_policy(SET CMP0077 NEW)
cmake_policy(SET CMP0091 NEW)

set(CMAKE_CONFIGURATION_TYPES "Debug;Release;RelWithDebInfo;MinSizeRel" CACHE STRING "" FORCE)
set(CMAKE_CXX_FLAGS_DEBUG "/MDd /Zi /Ob0 /Od /RTC1 /D_DEBUG")
set(CMAKE_CXX_FLAGS_RELEASE "/MD /O2 /Ob2 /DNDEBUG")
set(CMAKE_CXX_FLAGS_RELWITHDEBINFO "/MD /Zi /O2 /Ob1 /DNDEBUG")
set(CMAKE_CXX_FLAGS_MINSIZEREL "/MD /O1 /Ob1 /DNDEBUG")

if(MSVC)
    add_compile_options(
        $<$<CXX_COMPILER_ID:MSVC>:/W4 /WX /permissive- /Zc:__cplusplus /Zc:inline /Zc:throwingNew>
        $<$<CXX_COMPILER_ID:MSVC>:/external:W3 /external:anglebrackets>
    )
    add_compile_options(/wd4201 /wd4251 /wd4275 /wd4668 /wd4820 /wd5026 /wd5027 /wd5039 /wd5045)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -Werror -Wno-unused-parameter)
endif()

option(BUILD_RENDERER_DX12 "Build DirectX 12 renderer backend" ON)
option(BUILD_RENDERER_VULKAN "Build Vulkan renderer backend" OFF)
option(BUILD_TOOLS "Build asset pipeline tools" ON)
option(BUILD_TESTS "Build unit tests" OFF)
option(BUILD_EDITOR "Build level editor (experimental)" OFF)
option(ENABLE_PIX "Enable PIX/GPU profiling markers" ON)
option(ENABLE_TELEMETRY "Enable runtime telemetry/crash reporting" OFF)
option(USE_VCPKG "Use vcpkg for dependencies" ON)

# DirectX12 y DXC: rutas hardcodeadas para GitHub Actions windows-2022
if(BUILD_RENDERER_DX12)
    set(WINDOWS_SDK_ROOT "C:/Program Files (x86)/Windows Kits/10")
    set(WINDOWS_SDK_VERSION "10.0.19041.0")
    
    set(DirectX12_INCLUDE_DIRS "${WINDOWS_SDK_ROOT}/Include/${WINDOWS_SDK_VERSION}/um")
    set(DirectX12_LIBRARY_DIRS "${WINDOWS_SDK_ROOT}/Lib/${WINDOWS_SDK_VERSION}/um/x64")
    
    if(EXISTS "${DirectX12_INCLUDE_DIRS}/d3d12.h" AND EXISTS "${DirectX12_LIBRARY_DIRS}/d3d12.lib")
        set(DirectX12_INCLUDE_DIRS "${DirectX12_INCLUDE_DIRS}")
        set(DirectX12_LIBRARY_DIRS "${DirectX12_LIBRARY_DIRS}")
        set(DirectX12_LIBRARIES "d3d12;dxgi;dxguid")
        set(DirectX12_FOUND TRUE)
        message(STATUS "DirectX12 found at hardcoded path: ${DirectX12_INCLUDE_DIRS}")
    else()
        message(FATAL_ERROR "DirectX12 not found at expected GitHub Actions path. Windows SDK may not be installed.")
    endif()
    
    # DXC (DirectX Shader Compiler)
    set(DXC_INCLUDE_DIRS "${WINDOWS_SDK_ROOT}/Include/${WINDOWS_SDK_VERSION}/um")
    set(DXC_LIBRARY_DIRS "${WINDOWS_SDK_ROOT}/Lib/${WINDOWS_SDK_VERSION}/um/x64")
    
    if(EXISTS "${DXC_INCLUDE_DIRS}/dxcapi.h" AND EXISTS "${DXC_LIBRARY_DIRS}/dxcompiler.lib")
        set(DXC_INCLUDE_DIRS "${DXC_INCLUDE_DIRS}")
        set(DXC_LIBRARY_DIRS "${DXC_LIBRARY_DIRS}")
        set(DXC_LIBRARIES "dxcompiler")
        set(DXC_FOUND TRUE)
        message(STATUS "DXC found at hardcoded path")
    else()
        message(WARNING "DXC not found, shader compilation may not work")
    endif()
endif()

if(BUILD_RENDERER_VULKAN)
    find_package(Vulkan QUIET)
    if(NOT Vulkan_FOUND)
        message(WARNING "Vulkan SDK not found, Vulkan renderer disabled")
        set(BUILD_RENDERER_VULKAN OFF)
    endif()
endif()

if(USE_VCPKG)
    message(STATUS "Using vcpkg for dependencies")
    
    # Paquetes vcpkg core - todos QUIET con fallback
    set(VCPKG_CORE_PACKAGES fmt spdlog glm nlohmann_json entt miniaudio sol2 glfw3 imgui stb ktx tracy cgltf enet Catch2)
    
    foreach(pkg ${VCPKG_PACKAGES})
        find_package(${pkg} CONFIG)
        if(${pkg}_FOUND)
            message(STATUS "Found ${pkg}")
        else()
            message(WARNING "${pkg} not found in vcpkg, will use fallback/builtin")
            find_package(${pkg} QUIET)
            if(NOT ${pkg}_FOUND)
                message(WARNING "${pkg} not available, using fallback")
                set(${pkg}_AVAILABLE FALSE)
            else()
                set(${pkg}_AVAILABLE TRUE)
            endif()
        endif()
    endforeach()
    
    # Physics: opcional
    find_package(bullet3 QUIET)
    if(NOT bullet3_FOUND)
        message(WARNING "bullet3 not found in vcpkg, physics will use simple implementation")
        set(BULLET3_AVAILABLE FALSE)
    else()
        set(BULLET3_AVAILABLE TRUE)
    endif()
    
    # Opcionales
    find_package(ktx QUIET)
    if(NOT ktx_FOUND)
        message(WARNING "ktx not found, KTX texture support disabled")
    endif()
    
    find_package(tracy QUIET)
    if(NOT tracy_FOUND)
        message(WARNING "tracy not found, profiling disabled")
    endif()
    
    find_package(cgltf QUIET)
    if(NOT cgltf_FOUND)
        message(WARNING "cgltf not found, glTF loading may be limited")
    endif()
    
    find_package(enet QUIET)
    if(NOT enet_FOUND)
        message(WARNING "enet not found, networking will use simple implementation")
    endif()
    
    find_package(Catch2 CONFIG REQUIRED)
else()
    find_package(fmt REQUIRED)
    find_package(spdlog REQUIRED)
    find_package(glm REQUIRED)
    find_package(nlohmann_json REQUIRED)
    find_package(entt REQUIRED)
    find_package(bullet3 REQUIRED)
    find_package(miniaudio REQUIRED)
    find_package(sol2 REQUIRED)
    find_package(glfw3 REQUIRED)
    find_package(imgui REQUIRED)
    find_package(stb REQUIRED)
    find_package(ktx CONFIG REQUIRED)
    find_package(tracy CONFIG REQUIRED)
    find_package(cgltf CONFIG REQUIRED)
    find_package(enet CONFIG REQUIRED)
    find_package(Catch2 REQUIRED)
endif()

add_compile_definitions(
    COD3_PORT_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
    COD3_PORT_VERSION_MINOR=${PROJECT_VERSION_MINOR}
    COD3_PORT_VERSION_PATCH=${PROJECT_VERSION_PATCH}
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    _CRT_SECURE_NO_WARNINGS
    _SILENCE_CXX17_OLD_ALLOCATOR_MEMBERS_DEPRECIATION_WARNING
)

if(ENABLE_PIX)
    add_compile_definitions(COD3_ENABLE_PIX=1)
endif()

if(ENABLE_TELEMETRY)
    add_compile_definitions(COD3_ENABLE_TELEMETRY=1)
endif()

set(ENGINE_SRC ${CMAKE_CURRENT_SOURCE_DIR}/src)
set(ENGINE_INCLUDE ${CMAKE_CURRENT_SOURCE_DIR}/include)
set(ENGINE_SHADERS ${CMAKE_CURRENT_SOURCE_DIR}/shaders)

function(compile_shader shader_path entry_point profile output_var)
    get_filename_component(shader_name ${shader_path} NAME_WE)
    set(output_file ${CMAKE_CURRENT_BINARY_DIR}/shaders/${shader_name}_${entry_point}.dxil)

    add_custom_command(
        OUTPUT ${output_file}
        COMMAND ${DXC_DXC_EXECUTABLE}
            -T ${profile}
            -E ${entry_point}
            -Fo ${output_file}
            -Zi -Qstrip_reflect -Qstrip_debug
            -I ${ENGINE_SHADERS}
            ${shader_path}
        DEPENDS ${shader_path}
        COMMENT "Compiling shader ${shader_name} (${entry_point}, ${profile})"
        VERBATIM
    )

    set(${output_var} ${output_file} PARENT_SCOPE)
endfunction()

file(GLOB_RECURSE SHADER_HEADERS ${ENGINE_SHADERS}/*.h ${ENGINE_SHADERS}/*.hlsli)

add_subdirectory(src/core)
add_subdirectory(src/renderer)
add_subdirectory(src/gameplay)
add_subdirectory(src/physics)
add_subdirectory(src/audio)
add_subdirectory(src/network)
add_subdirectory(src/platform)

# Tools: solo si existen los directorios
if(BUILD_TOOLS)
    if(EXISTS "${CMAKE_SOURCE_DIR}/tools/asset-converter")
        add_subdirectory(${CMAKE_SOURCE_DIR}/tools/asset-converter)
    else()
        message(WARNING "asset-converter directory not found, skipping")
    endif()
    
    if(EXISTS "${CMAKE_SOURCE_DIR}/tools/map-converter")
        add_subdirectory(${CMAKE_SOURCE_DIR}/tools/map-converter)
    else()
        message(WARNING "map-converter directory not found, skipping")
    endif()
endif()

if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

add_executable(CoD3Port WIN32
    src/platform/win32/WinMain.cpp
)

# target_link_libraries(CoD3Port PRIVATE CoD3Engine)

if(WIN32)
    target_sources(CoD3Port PRIVATE
        src/platform/win32/CoD3Port.rc
    )
endif()

install(TARGETS CoD3Port
    RUNTIME DESTINATION bin
)

install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/include/ DESTINATION include
    FILES_MATCHING PATTERN "*.h" PATTERN "*.hpp" PATTERN "*.inl"
)

include(CPack)
set(CPACK_PACKAGE_NAME "CoD3Port")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "Native Windows 10 Port of Call of Duty 3")
set(CPACK_PACKAGE_VENDOR "CoD3Port Team")
set(CPACK_GENERATOR "WIX;ZIP")
