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
option(BUILD_TOOLS "Build asset pipeline tools" OFF)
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

set(BUILD_RENDERER_VULKAN OFF)
set(USE_VCPKG OFF)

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

# Solo agregar subdirectorios que existan
foreach(dir core renderer gameplay physics audio network platform)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/${dir}/CMakeLists.txt")
        add_subdirectory(src/${dir})
    else()
        message(WARNING "src/${dir}/CMakeLists.txt not found, skipping")
    endif()
endforeach()

set(BUILD_TOOLS OFF)
set(BUILD_TESTS OFF)
set(BUILD_RENDERER_VULKAN OFF)
set(USE_VCPKG OFF)

# WinMain.cpp debe existir
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/platform/win32/WinMain.cpp")
    add_executable(CoD3Port WIN32
    src/platform/win32/WinMain.cpp
)

target_include_directories(CoD3Port PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/include
    ${CMAKE_CURRENT_SOURCE_DIR}/src
    ${CMAKE_CURRENT_SOURCE_DIR}/src/core
)
    
    # Resource file opcional
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/src/platform/win32/CoD3Port.rc")
        target_sources(CoD3Port PRIVATE
            src/platform/win32/CoD3Port.rc
        )
    else()
        message(WARNING "CoD3Port.rc not found, building without resources")
    endif()
else()
    message(FATAL_ERROR "WinMain.cpp not found at src/platform/win32/WinMain.cpp")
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


