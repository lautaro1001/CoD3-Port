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

# DirectX12 y DXC: búsqueda exhaustiva en GitHub Actions windows-2022
if(BUILD_RENDERER_DX12)
    # 1. Intentar find_package nativo
    find_package(DirectX12 QUIET)
    find_package(DXC QUIET)
    
    if(NOT DirectX12_FOUND)
        message(STATUS "DirectX12 not found via find_package, searching all Windows SDK locations...")
        
        # Rutas exhaustivas donde puede estar Windows SDK en GitHub Actions
        set(WINDOWS_SDK_SEARCH_PATHS
            "$ENV{WindowsSdkDir}"
            "$ENV{WindowsSDKDir}"
            "C:/Program Files (x86)/Windows Kits/10"
            "C:/Program Files/Windows Kits/10"
            "C:/Program Files (x86)/Windows Kits/10"
            "C:/Windows Kits/10"
        )
        
        # También buscar en ProgramFiles(x86) y ProgramFiles
        if(DEFINED ENV{ProgramFiles(x86)})
            list(APPEND WINDOWS_SDK_SEARCH_PATHS "$ENV{ProgramFiles(x86)}/Windows Kits/10")
        endif()
        if(DEFINED ENV{ProgramFiles})
            list(APPEND WINDOWS_SDK_SEARCH_PATHS "$ENV{ProgramFiles}/Windows Kits/10")
        endif()
        if(DEFINED ENV{ProgramW6432})
            list(APPEND WINDOWS_SDK_SEARCH_PATHS "$ENV{ProgramW6432}/Windows Kits/10")
        endif()
        
        # GitHub Actions specific paths
        list(APPEND WINDOWS_SDK_SEARCH_PATHS "C:/hostedtoolcache/windows/WindowsSDK")
        
        message(STATUS "Searching Windows SDK in: ${WINDOWS_SDK_SEARCH_PATHS}")
        
        foreach(sdk_root ${WINDOWS_SDK_SEARCH_PATHS})
            if(sdk_root AND EXISTS "${sdk_root}")
                message(STATUS "Checking SDK root: ${sdk_root}")
                # Buscar todas las versiones de SDK 10.0.*
                file(GLOB sdk_include_dirs "${sdk_root}/Include/10.0.*")
                if(sdk_include_dirs)
                    list(SORT sdk_include_dirs)
                    list(REVERSE sdk_include_dirs)  # versión más reciente primero
                    foreach(include_dir ${sdk_include_dirs})
                        # Verificar que tiene headers de DirectX12
                        if(EXISTS "${include_dir}/um/d3d12.h" AND EXISTS "${include_dir}/um/dxgi.h")
                            # Encontrar directorio de libs correspondiente
                            get_filename_component(sdk_version "${include_dir}" NAME)
                            set(lib_dir "${sdk_root}/Lib/${sdk_version}/um/x64")
                            if(EXISTS "${lib_dir}/d3d12.lib")
                                set(DirectX12_INCLUDE_DIRS "${include_dir}")
                                set(DirectX12_LIBRARY_DIRS "${lib_dir}")
                                set(DirectX12_LIBRARIES "d3d12;dxgi;dxguid")
                                set(DirectX12_FOUND TRUE)
                                message(STATUS "DirectX12 FOUND at: ${include_dir}")
                                message(STATUS "  Libs at: ${lib_dir}")
                                break()
                            endif()
                        endif()
                    endforeach()
                endif()
            endif()
        endforeach()
        
        if(NOT DirectX12_FOUND)
            # Último intento: buscar en toda la unidad C: (limitado)
            message(WARNING "DirectX12 not found in standard locations, doing broader search...")
            execute_process(
                COMMAND powershell -Command "Get-ChildItem -Path 'C:/Program Files*', 'C:/Program Files (x86)*' -Recurse -Filter 'd3d12.h' -ErrorAction SilentlyContinue | Select-Object -First 1 -ExpandProperty DirectoryName"
                OUTPUT_VARIABLE DX12_H_PATH
                OUTPUT_STRIP_TRAILING_WHITESPACE
            )
            if(DX12_H_PATH AND EXISTS "${DX12_H_PATH}")
                get_filename_component(include_dir "${DX12_H_PATH}" DIRECTORY)
                get_filename_component(sdk_version "${include_dir}" NAME)
                get_filename_component(sdk_root "${include_dir}" DIRECTORY)
                get_filename_component(sdk_root "${sdk_root}" DIRECTORY)
                get_filename_component(sdk_root "${sdk_root}" DIRECTORY)  # Subir 4 niveles: Include/10.0.xxx/um -> SDK root
                set(lib_dir "${sdk_root}/Lib/${sdk_version}/um/x64")
                if(EXISTS "${lib_dir}/d3d12.lib")
                    set(DirectX12_INCLUDE_DIRS "${include_dir}")
                    set(DirectX12_LIBRARY_DIRS "${lib_dir}")
                    set(DirectX12_LIBRARIES "d3d12;dxgi;dxguid")
                    set(DirectX12_FOUND TRUE)
                    message(STATUS "DirectX12 FOUND via PowerShell search at: ${include_dir}")
                endif()
            endif()
            
            if(NOT DirectX12_FOUND)
                message(FATAL_ERROR "DirectX12 not found. Windows SDK may not be installed on this runner.")
            endif()
        endif()
    endif()
    
    if(NOT DXC_FOUND)
        if(DirectX12_FOUND)
            # DXC suele estar en el mismo SDK
            find_path(DXC_INCLUDE_DIR dxcapi.h PATHS "${DirectX12_INCLUDE_DIRS}/../.." PATH_SUFFIXES include)
            find_library(DXC_LIBRARY dxcompiler PATHS "${DirectX12_LIBRARY_DIRS}/../../Lib" PATH_SUFFIXES x64)
            if(DXC_INCLUDE_DIR AND DXC_LIBRARY)
                set(DXC_FOUND TRUE)
                set(DXC_INCLUDE_DIRS ${DXC_INCLUDE_DIR})
                set(DXC_LIBRARIES ${DXC_LIBRARY})
                message(STATUS "DXC FOUND at: ${DXC_INCLUDE_DIR}")
            else()
                # Buscar DXC standalone
                find_path(DXC_INCLUDE_DIR dxcapi.h PATHS "C:/Program Files (x86)/Windows Kits/10" PATH_SUFFIXES include)
                find_library(DXC_LIBRARY dxcompiler PATHS "C:/Program Files (x86)/Windows Kits/10" PATH_SUFFIXES Lib)
                if(DXC_INCLUDE_DIR AND DXC_LIBRARY)
                    set(DXC_FOUND TRUE)
                    set(DXC_INCLUDE_DIRS ${DXC_INCLUDE_DIR})
                    set(DXC_LIBRARIES ${DXC_LIBRARY})
                else()
                    message(WARNING "DXC not found, shader compilation may not work")
                endif()
            endif()
        endif()
    endif()
endif()

if(BUILD_RENDERER_VULKAN)
    find_package(Vulkan REQUIRED)
endif()

if(USE_VCPKG)
    # Paquetes vcpkg - nombres exactos
    find_package(fmt CONFIG REQUIRED)
    find_package(spdlog CONFIG REQUIRED)
    find_package(glm CONFIG REQUIRED)
    find_package(nlohmann_json CONFIG REQUIRED)
    find_package(entt CONFIG REQUIRED)
    find_package(bullet3 CONFIG REQUIRED)
    find_package(miniaudio CONFIG REQUIRED)
    find_package(sol2 CONFIG REQUIRED)
    find_package(glfw3 CONFIG REQUIRED)
    find_package(imgui CONFIG REQUIRED)
    find_package(stb CONFIG REQUIRED)
    find_package(ktx CONFIG REQUIRED)
    find_package(tracy CONFIG REQUIRED)
    find_package(cgltf CONFIG REQUIRED)
    find_package(enet CONFIG REQUIRED)
    find_package(Catch2 CONFIG REQUIRED)  # Catch2 con mayúscula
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
    find_package(ktx REQUIRED)
    find_package(tracy REQUIRED)
    find_package(cgltf REQUIRED)
    find_package(enet REQUIRED)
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

if(BUILD_TOOLS)
    add_subdirectory(${CMAKE_SOURCE_DIR}/tools/asset-converter)
    add_subdirectory(${CMAKE_SOURCE_DIR}/tools/map-converter)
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
