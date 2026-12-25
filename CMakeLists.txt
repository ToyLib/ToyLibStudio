cmake_minimum_required(VERSION 3.16)

project(ToyLibStudio)
set(GAME_TARGET GameApp)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ============================================================
# Project paths
# ============================================================

set(TOYLIB_PATH ToyLib)
set(TOYKIT_PATH ToyKit)
set(GAME_PATH   Game)
set(TOOLS_PATH  ToyKitGear/Apps)

# ============================================================
# Windows / vcpkg settings
# ============================================================

if(WIN32)

    if(NOT DEFINED ENV{VCPKG_ROOT})
        message(FATAL_ERROR "環境変数 VCPKG_ROOT が設定されていません。vcpkg のインストール先を設定してください。")
    endif()

    file(TO_CMAKE_PATH "$ENV{VCPKG_ROOT}" VCPKG_ROOT)
    set(VCPKG_TRIPLET "x64-windows")

    set(
        VCPKG_INC_DIR
        "${VCPKG_ROOT}/installed/${VCPKG_TRIPLET}/include"
    )

    set(
        VCPKG_LIB_DIR
        "${VCPKG_ROOT}/installed/${VCPKG_TRIPLET}/lib"
    )

    set(
        VCPKG_BIN_DIR
        "${VCPKG_ROOT}/installed/${VCPKG_TRIPLET}/bin"
    )

endif()

# ============================================================
# OpenGL
# ============================================================

option(TOY_ENABLE_OPENGL "Build the OpenGL backend alongside Vulkan" ON)
add_compile_definitions(TOY_ENABLE_OPENGL=$<BOOL:${TOY_ENABLE_OPENGL}>)
if(TOY_ENABLE_OPENGL)
    find_package(OpenGL REQUIRED)
endif()

# ============================================================
# Vulkan
# ============================================================

find_package(Vulkan REQUIRED)

# ============================================================
# Source files
# ============================================================

# ToyLib
file(
    GLOB_RECURSE TOYLIB_SOURCES
    CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/${TOYLIB_PATH}/src/*.cpp"
)

# ToyKit
file(
    GLOB_RECURSE TOYKIT_SOURCES
    CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/${TOYKIT_PATH}/src/*.cpp"
)

option(TOY_BUILD_GAMEAPP "Build the Studio launcher and registered games" ON)
option(TOY_BUILD_GEAR_DEBUG "Build GearDebug without GameApp" OFF)
option(TOY_DEVELOPMENT_MODE "Use the source project and enable development entry points" ON)
if(NOT TOY_DEVELOPMENT_MODE)
    set(TOY_BUILD_STUDIO OFF)
endif()
option(TOY_BUILD_STUDIO "Build the Studio authoring tools and add them to the launcher" ON)
if(TOY_BUILD_GAMEAPP)
    include(cmake/GenerateGameFactories.cmake)
    set(GAME_GENERATED_DIR "${CMAKE_CURRENT_BINARY_DIR}/generated")
    set(game_dir "${CMAKE_CURRENT_SOURCE_DIR}/${GAME_PATH}")
    set(sandbox_dir "${CMAKE_CURRENT_SOURCE_DIR}/Sandbox")
    set(tool_dir "${CMAKE_CURRENT_SOURCE_DIR}/${TOOLS_PATH}")
    set(TOY_KIT_GAME "" CACHE STRING "Build a single ToyKit game by its Game directory ID")
    if(TOY_KIT_GAME)
        if(NOT TOY_KIT_GAME MATCHES "^[a-zA-Z_][a-zA-Z_0-9]*$")
            message(FATAL_ERROR "Invalid TOY_KIT_GAME ID")
        endif()
        set(launcher_entries "${game_dir}/${TOY_KIT_GAME}/Entry.h")
        read_project_kind("${launcher_entries}" kind)
        if(NOT kind STREQUAL "ToyKit")
            message(FATAL_ERROR "TOY_KIT_GAME requires // @project ToyKit in ${launcher_entries}")
        endif()
    elseif(NOT TOY_BUILD_STUDIO)
        collect_launcher_entries("${game_dir}" "" launcher_entries)
    else()
        collect_launcher_entries("${game_dir}" "${tool_dir}" launcher_entries)
    endif()
    generate_game_factories("${launcher_entries}" "${tool_dir}" "${GAME_GENERATED_DIR}/GameFactories.h")

    # Registration, compilation and resource copies use the same selection.
    set(kit_sources "")
    set(generated_sources "")
    set(generated_projects "")
    set(GAME_SOURCES "")
    set(GAME_ASSET_PATHS "")
    set(runtime_projects "")
    foreach(entry IN LISTS launcher_entries)
        get_filename_component(folder "${entry}" DIRECTORY)
        get_filename_component(parent "${folder}" DIRECTORY)
        if(parent STREQUAL game_dir OR parent STREQUAL sandbox_dir)
            file(RELATIVE_PATH project_path "${CMAKE_SOURCE_DIR}" "${folder}")
            list(APPEND runtime_projects "${project_path}")
            file(GLOB_RECURSE sources CONFIGURE_DEPENDS "${folder}/*.cpp")
            read_project_kind("${entry}" kind)
            if(kind STREQUAL "ToyKit")
                list(APPEND kit_sources ${sources})
            elseif(kind STREQUAL "ToyGen")
                list(APPEND generated_sources ${sources})
                get_filename_component(id "${folder}" NAME)
                list(APPEND generated_projects "${id}")
            else()
                list(APPEND GAME_SOURCES ${sources})
            endif()
            file(GLOB resources RELATIVE "${CMAKE_SOURCE_DIR}" CONFIGURE_DEPENDS
                "${folder}/Assets" "${folder}/Scripts" "${folder}/KitGear")
            list(APPEND GAME_ASSET_PATHS ${resources})
        endif()
    endforeach()
endif()


# ============================================================
# GLAD
# ============================================================

if(TOY_ENABLE_OPENGL)
    add_library(glad STATIC "${CMAKE_SOURCE_DIR}/${TOYLIB_PATH}/External/glad/src/glad.c")
    target_include_directories(glad PUBLIC "${CMAKE_SOURCE_DIR}/${TOYLIB_PATH}/External/glad/include")
    set(TOY_GL_LIBRARIES OpenGL::GL glad)
endif()

# ============================================================
# stb_vorbis
# ============================================================

add_library(
    stb_vorbis
    STATIC
    "${CMAKE_SOURCE_DIR}/${TOYLIB_PATH}/External/stb_vorbis.c"
)

# ============================================================
# Renderer backends
# ============================================================

if(NOT TOY_ENABLE_OPENGL)
    list(FILTER TOYLIB_SOURCES EXCLUDE REGEX "/(Render/GL/|Asset/Geometry/GL/|Graphics/Effect/GLParticleBackend[.]cpp$)")
endif()


# ============================================================
# エンジンとキットの公開ヘッダーは依存先から利用側へだけ伝える。
# ============================================================

option(BUILD_TESTING "Build regression tests" OFF)
set(GAME_MAIN "${CMAKE_SOURCE_DIR}/${TOYLIB_PATH}/src/Engine/Core/main.cpp")
list(REMOVE_ITEM TOYLIB_SOURCES "${GAME_MAIN}")
add_library(ToyLib STATIC ${TOYLIB_SOURCES})
if(CMAKE_GENERATOR STREQUAL "Xcode")
    target_compile_definitions(ToyLib PRIVATE "$<$<CONFIG:Debug>:TOY_SHADER_REFLECTION=1>")
else()
    set_property(SOURCE
        ToyLib/src/Render/VK/Pipeline/ShaderValidation.cpp
        ToyLib/src/Render/VK/Pipeline/ShaderReflection.cpp
        ToyLib/src/Render/VK/Pipeline/VKPipeline.cpp
        ToyLib/src/Render/VK/Pipeline/VKComputePipeline.cpp
        APPEND PROPERTY COMPILE_DEFINITIONS "$<$<CONFIG:Debug>:TOY_SHADER_REFLECTION=1>")
endif()
# External/lua には単体実行用の lua.c と luac.c を含めない。
set(LUA_DIR "${CMAKE_SOURCE_DIR}/${TOYKIT_PATH}/External/lua")
file(GLOB LUA_SOURCES CONFIGURE_DEPENDS "${LUA_DIR}/*.c")
add_library(ToyKitLua STATIC ${LUA_SOURCES})
target_include_directories(ToyKitLua PUBLIC "${LUA_DIR}")

add_library(ToyKit STATIC ${TOYKIT_SOURCES})
option(TOY_CHARACTER_PROFILE "Instrument character simulation and Lua heap for CharacterBench" OFF)
if(TOY_CHARACTER_PROFILE)
    set_property(SOURCE ToyKit/src/KitCharacter/CharacterRuntime.cpp
        ToyKit/src/KitCharacter/ActionController.cpp ToyKit/src/KitCharacter/StateGraph.cpp
        ToyKit/src/KitCharacter/CharacterRegistry.cpp
        ToyKit/src/KitScript/LuaEngine.cpp
        APPEND PROPERTY COMPILE_DEFINITIONS TOY_CHARACTER_PROFILE)
endif()
target_include_directories(ToyKit PUBLIC "${CMAKE_SOURCE_DIR}/${TOYKIT_PATH}/include")
target_link_libraries(ToyKit PUBLIC ToyLib PRIVATE ToyKitLua)

function(use_toylib_pch target)
    target_precompile_headers(${target} PRIVATE "${CMAKE_SOURCE_DIR}/${TOYLIB_PATH}/include/ToyLib.h")
endfunction()
use_toylib_pch(ToyLib)
use_toylib_pch(ToyKit)

# ランチャーは制作ツールを無効にした構成でも GameApp が所有する。
if(TOY_BUILD_GAMEAPP)
    add_executable(${GAME_TARGET}
        "${GAME_MAIN}"
        Studio/RegisterGame.cpp
        Studio/Launcher/Launcher.cpp
    )
    if(TOY_DEVELOPMENT_MODE)
        target_sources(${GAME_TARGET} PRIVATE
            Studio/Launcher/LauncherWindow.cpp
            Studio/ToyLua/Runtime.cpp
            Studio/ToyLua/Playground.cpp
            Studio/ToyLua/ToyPreview.cpp
            Studio/Launcher/SettingsFile.cpp
            Studio/Launcher/SettingsPanel.cpp)
    else()
        target_compile_definitions(${GAME_TARGET} PRIVATE TOY_DISTRIBUTION)
        target_compile_definitions(ToyLib PRIVATE TOY_DISTRIBUTION)
        string(SHA256 package_id "${runtime_projects}")
        set_property(SOURCE ToyLib/src/Engine/Runtime/SingleInstance.cpp APPEND PROPERTY
            COMPILE_DEFINITIONS TOY_PACKAGE_ID="${package_id}")
    endif()
    target_include_directories(${GAME_TARGET} PRIVATE "${LUA_DIR}")
    if(BUILD_TESTING)
        add_executable(ToyLuaTests EXCLUDE_FROM_ALL tests/Studio/ToyLuaTests.cpp Studio/ToyLua/Runtime.cpp)
        target_include_directories(ToyLuaTests PRIVATE Studio)
        target_link_libraries(ToyLuaTests PRIVATE ToyKitLua SDL3::SDL3 SDL3_image::SDL3_image SDL3_ttf::SDL3_ttf)
        add_test(NAME ToyLuaTests COMMAND ToyLuaTests)
    endif()

    # 開発中はソースのルートを作業ディレクトリにして起動し、設定やアセットを直接読み書きする
    set_target_properties(
        ${GAME_TARGET}
        PROPERTIES
        VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
    )

    # macOS: ランチャーのタイトルバーの設定 (Objective-C++)
    if(APPLE AND TOY_DEVELOPMENT_MODE)
        enable_language(OBJCXX)
        set(MAC_WINDOW_SOURCE "${CMAKE_SOURCE_DIR}/Studio/Launcher/MacWindow.mm")
        target_sources(${GAME_TARGET} PRIVATE "${MAC_WINDOW_SOURCE}")
        set_source_files_properties("${MAC_WINDOW_SOURCE}" PROPERTIES COMPILE_OPTIONS "-fobjc-arc" SKIP_PRECOMPILE_HEADERS ON)
        target_link_libraries(${GAME_TARGET} PRIVATE "-framework AppKit")
    endif()
endif()

# ============================================================
# Include directories
# ============================================================

target_include_directories(
    ToyLib
    PUBLIC
    "${CMAKE_SOURCE_DIR}/${TOYLIB_PATH}/include"
    "${CMAKE_SOURCE_DIR}/${TOYLIB_PATH}/External"
)
if(TOY_BUILD_GAMEAPP)
    target_include_directories(
        ${GAME_TARGET}
        PRIVATE
        "${CMAKE_SOURCE_DIR}/Studio"
        "${game_dir}"
        "${sandbox_dir}"
        "$<$<BOOL:${TOY_BUILD_STUDIO}>:${tool_dir}>"
        "${GAME_GENERATED_DIR}"
    )
endif()

# ============================================================
# Linux SDL3 fallback
# ============================================================

option(
    TOYLIB_LINUX_USE_VENDORED_SDL3
    "Linux: use vendored SDL3 sources when system packages are not available"
    ON
)

set(
    TOYLIB_EXTERNAL_DIR
    "${CMAKE_SOURCE_DIR}/${TOYLIB_PATH}/External"
    CACHE PATH
    "External dependencies root (ToyLib/External)"
)

set(
    TOYLIB_SDL3_SOURCE_DIR
    "${TOYLIB_EXTERNAL_DIR}/SDL3"
    CACHE PATH
    "Path to SDL3 source dir"
)

set(
    TOYLIB_SDL3_IMAGE_SOURCE_DIR
    "${TOYLIB_EXTERNAL_DIR}/SDL3_image"
    CACHE PATH
    "Path to SDL3_image source dir"
)

set(
    TOYLIB_SDL3_TTF_SOURCE_DIR
    "${TOYLIB_EXTERNAL_DIR}/SDL3_ttf"
    CACHE PATH
    "Path to SDL3_ttf source dir"
)

function(
    toy_linux_add_subdirectory_if_exists
    dir
    build_subdir
    out_var
)

    if(EXISTS "${dir}/CMakeLists.txt")

        add_subdirectory(
            "${dir}"
            "${build_subdir}"
            EXCLUDE_FROM_ALL
        )

        set(${out_var} TRUE PARENT_SCOPE)

    else()

        set(${out_var} FALSE PARENT_SCOPE)

    endif()

endfunction()

function(toy_linux_find_or_vendored_sdl3)

    # --------------------------------------------------------
    # SDL3
    # --------------------------------------------------------

    find_package(SDL3 QUIET CONFIG)

    if(NOT SDL3_FOUND AND TOYLIB_LINUX_USE_VENDORED_SDL3)

        message(
            STATUS
            "Linux: SDL3 not found. Falling back to vendored source: ${TOYLIB_SDL3_SOURCE_DIR}"
        )

        toy_linux_add_subdirectory_if_exists(
            "${TOYLIB_SDL3_SOURCE_DIR}"
            "${CMAKE_BINARY_DIR}/_deps/sdl3-build"
            _ok_sdl3
        )

        if(NOT _ok_sdl3 OR NOT TARGET SDL3::SDL3)

            message(
                FATAL_ERROR
                "Linux: SDL3 not found.\n"
                "  - Install system package (e.g. libsdl3-dev) OR\n"
                "  - Put SDL3 sources at: ${TOYLIB_SDL3_SOURCE_DIR}\n"
                "  - Or set -DTOYLIB_LINUX_USE_VENDORED_SDL3=OFF."
            )

        endif()

    elseif(NOT SDL3_FOUND)

        message(
            FATAL_ERROR
            "Linux: SDL3 not found.\n"
            "Install system package or enable vendored SDL3."
        )

    endif()

    # --------------------------------------------------------
    # SDL3_image
    # --------------------------------------------------------

    find_package(SDL3_image QUIET CONFIG)

    if(
        NOT SDL3_image_FOUND
        AND TOYLIB_LINUX_USE_VENDORED_SDL3
    )

        message(
            STATUS
            "Linux: SDL3_image not found. Falling back to vendored source: ${TOYLIB_SDL3_IMAGE_SOURCE_DIR}"
        )

        set(
            SDLIMAGE_VENDORED
            ON
            CACHE BOOL
            "Use vendored dependencies for SDL3_image"
            FORCE
        )

        toy_linux_add_subdirectory_if_exists(
            "${TOYLIB_SDL3_IMAGE_SOURCE_DIR}"
            "${CMAKE_BINARY_DIR}/_deps/sdl3_image-build"
            _ok_sdl3_image
        )

        if(
            NOT _ok_sdl3_image
            OR NOT TARGET SDL3_image::SDL3_image
        )

            message(
                FATAL_ERROR
                "Linux: SDL3_image not found.\n"
                "  - Install system package OR\n"
                "  - Put SDL3_image sources at: ${TOYLIB_SDL3_IMAGE_SOURCE_DIR}"
            )

        endif()

    elseif(NOT SDL3_image_FOUND)

        message(
            FATAL_ERROR
            "Linux: SDL3_image not found."
        )

    endif()

    # --------------------------------------------------------
    # SDL3_ttf
    # --------------------------------------------------------

    find_package(SDL3_ttf QUIET CONFIG)

    if(
        NOT SDL3_ttf_FOUND
        AND TOYLIB_LINUX_USE_VENDORED_SDL3
    )

        message(
            STATUS
            "Linux: SDL3_ttf not found. Falling back to vendored source: ${TOYLIB_SDL3_TTF_SOURCE_DIR}"
        )

        set(
            SDLTTF_VENDORED
            ON
            CACHE BOOL
            "Use vendored dependencies for SDL3_ttf"
            FORCE
        )

        toy_linux_add_subdirectory_if_exists(
            "${TOYLIB_SDL3_TTF_SOURCE_DIR}"
            "${CMAKE_BINARY_DIR}/_deps/sdl3_ttf-build"
            _ok_sdl3_ttf
        )

        if(
            NOT _ok_sdl3_ttf
            OR NOT TARGET SDL3_ttf::SDL3_ttf
        )

            message(
                FATAL_ERROR
                "Linux: SDL3_ttf not found.\n"
                "  - Install system package OR\n"
                "  - Put SDL3_ttf sources at: ${TOYLIB_SDL3_TTF_SOURCE_DIR}"
            )

        endif()

    elseif(NOT SDL3_ttf_FOUND)

        message(
            FATAL_ERROR
            "Linux: SDL3_ttf not found."
        )

    endif()

endfunction()

# ============================================================
# Platform settings
# ============================================================

if(WIN32)

    # ========================================================
    # Windows
    # ========================================================

    message(STATUS "Configuring for Windows build")

    find_package(SDL3 CONFIG REQUIRED)
    find_package(SDL3_image CONFIG REQUIRED)
    find_package(SDL3_ttf CONFIG REQUIRED)
    find_package(OpenAL CONFIG REQUIRED)

    target_include_directories(
        ToyLib
        PUBLIC
        "${VCPKG_INC_DIR}"
    )

    target_link_libraries(
        ToyLib
        PUBLIC
        ${TOY_GL_LIBRARIES}
        Vulkan::Vulkan
        SDL3::SDL3
        SDL3_image::SDL3_image
        SDL3_ttf::SDL3_ttf
        OpenAL::OpenAL
        stb_vorbis
    )

    target_compile_definitions(
        ToyLib
        PUBLIC
        SDL_MAIN_HANDLED
    )

    if(MSVC)

        target_compile_options(
            ToyLib
            PUBLIC
            /utf-8
            /Zc:preprocessor
            /MP
        )

        if(TOY_BUILD_GAMEAPP)
            target_link_options(${GAME_TARGET} PRIVATE /SUBSYSTEM:CONSOLE)
        endif()

    endif()

    # --------------------------------------------------------
    # DLL copy
    # --------------------------------------------------------

    set(
        DLL_FILES

        "${VCPKG_BIN_DIR}/SDL3.dll"
        "${VCPKG_BIN_DIR}/SDL3_image.dll"
        "${VCPKG_BIN_DIR}/jpeg62.dll"
        "${VCPKG_BIN_DIR}/libpng16.dll"
        "${VCPKG_BIN_DIR}/libz.dll"
        "${VCPKG_BIN_DIR}/SDL3_ttf.dll"

        "${VCPKG_BIN_DIR}/fmt.dll"

        "${VCPKG_BIN_DIR}/freetype.dll"
        "${VCPKG_BIN_DIR}/bz2.dll"

        "${VCPKG_BIN_DIR}/openal32.dll"
    )

    foreach(dll ${DLL_FILES})

        if(TOY_BUILD_GAMEAPP AND EXISTS "${dll}")

            add_custom_command(
                TARGET ${GAME_TARGET}
                POST_BUILD

                COMMAND
                    ${CMAKE_COMMAND}
                    -E copy_if_different
                    "${dll}"
                    "$<TARGET_FILE_DIR:${GAME_TARGET}>"

                COMMENT
                    "Copying ${dll}"

                VERBATIM
            )

        endif()

    endforeach()

elseif(UNIX AND NOT APPLE)

    # ========================================================
    # Linux
    # ========================================================

    message(
        STATUS
        "Configuring for Linux build (APT/system packages + SDL3 source fallback)"
    )

    toy_linux_find_or_vendored_sdl3()

    find_package(OpenAL REQUIRED)

    target_link_libraries(
        ToyLib
        PUBLIC
        ${TOY_GL_LIBRARIES}
        Vulkan::Vulkan
        SDL3::SDL3
        SDL3_image::SDL3_image
        SDL3_ttf::SDL3_ttf
        OpenAL::OpenAL
        stb_vorbis
    )

    target_compile_definitions(
        ToyLib
        PUBLIC
        SDL_MAIN_HANDLED
    )

elseif(APPLE)

    # ========================================================
    # macOS
    # ========================================================

    message(STATUS "Configuring for macOS build")

    find_package(
        SDL3
        REQUIRED
        CONFIG
        HINTS
        /opt/homebrew/opt/sdl3
        /usr/local/opt/sdl3
    )

    find_package(
        SDL3_image
        REQUIRED
        CONFIG
        HINTS
        /opt/homebrew/opt/sdl3_image
        /usr/local/opt/sdl3_image
    )

    find_package(
        SDL3_ttf
        REQUIRED
        CONFIG
        HINTS
        /opt/homebrew/opt/sdl3_ttf
        /usr/local/opt/sdl3_ttf
    )

    find_package(
        OpenAL
        REQUIRED
        HINTS
        /opt/homebrew/opt/openal-soft
        /usr/local/opt/openal-soft
    )

    target_include_directories(
        ToyLib
        PUBLIC

        /opt/homebrew/include
        /usr/local/include

        ${OPENAL_INCLUDE_DIR}
        ${MPG123_INCLUDE_DIR}
    )

    target_link_libraries(
        ToyLib
        PUBLIC

        ${TOY_GL_LIBRARIES}
        Vulkan::Vulkan

        SDL3::SDL3
        SDL3_image::SDL3_image
        SDL3_ttf::SDL3_ttf

        stb_vorbis

        ${OPENAL_LIBRARY}
    )

    if(TOY_BUILD_GAMEAPP)
        set_target_properties(${GAME_TARGET} PROPERTIES BUILD_WITH_INSTALL_RPATH TRUE
            INSTALL_RPATH "@executable_path/../lib;/opt/homebrew/lib;/usr/local/lib")
    endif()

endif()

if(TOY_BUILD_GAMEAPP OR TOY_BUILD_GEAR_DEBUG)
    include(cmake/GearTargets.cmake)
endif()
# ライブラリの検証だけならゲーム登録やシェーダーの生成は不要。
if(NOT TOY_BUILD_GAMEAPP)
    if(BUILD_TESTING)
        enable_testing()
        add_subdirectory(tests)
    endif()
    if(NOT (BUILD_TESTING AND TOY_BUILD_GEAR_DEBUG))
        return()
    endif()
else()
    if(NOT TOY_KIT_GAME)
        add_subdirectory(ToyGen)
    endif()
    include(cmake/ProjectTargets.cmake)
    if(TOY_DEVELOPMENT_MODE)
        target_link_libraries(${GAME_TARGET} PRIVATE GearDebug)
        if(NOT TOY_KIT_GAME)
            target_link_libraries(${GAME_TARGET} PRIVATE GearEditor)
        endif()
    else()
        target_link_libraries(${GAME_TARGET} PRIVATE ToyKit)
    endif()
    if(TARGET ToyGen)
        target_link_libraries(${GAME_TARGET} PRIVATE ToyGen)
    endif()
endif()

# ============================================================
# Vulkan shader compiler
# GLSL -> SPIR-V
# ============================================================

set(
    VK_SHADER_SRC_DIR
    "${CMAKE_SOURCE_DIR}/${TOYLIB_PATH}/Shaders/VK/src"
)

set(
    VK_SHADER_SPV_DIR
    "${CMAKE_SOURCE_DIR}/${TOYLIB_PATH}/Shaders/VK/spv"
)

# ------------------------------------------------------------
# Find glslc
# ------------------------------------------------------------

if(WIN32)

    find_program(
        GLSLC_EXECUTABLE
        NAMES
        glslc.exe
        glslc
        HINTS
        "${VCPKG_ROOT}/installed/${VCPKG_TRIPLET}/tools/shaderc"
        "${VCPKG_BIN_DIR}"
    )

elseif(APPLE)

    find_program(
        GLSLC_EXECUTABLE
        NAMES
        glslc
        HINTS
        /opt/homebrew/bin
        /usr/local/bin
    )

else()

    find_program(
        GLSLC_EXECUTABLE
        NAMES
        glslc
        HINTS
        /usr/bin
        /usr/local/bin
    )

endif()

if(NOT GLSLC_EXECUTABLE)

    message(
        FATAL_ERROR
        "glslc was not found.\n"
        "\n"
        "Windows:\n"
        "  vcpkg install shaderc:x64-windows\n"
        "\n"
        "macOS:\n"
        "  brew install shaderc\n"
        "\n"
        "Linux:\n"
        "  Install glslc / shaderc package.\n"
    )

endif()

message(
    STATUS
    "Vulkan shader compiler: ${GLSLC_EXECUTABLE}"
)

if(TOY_BUILD_GAMEAPP)
    find_package(Python3 3.9 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_executable(LuaActionScan EXCLUDE_FROM_ALL tests/Studio/LuaActionScan.cpp)
        target_include_directories(LuaActionScan PRIVATE "${CMAKE_SOURCE_DIR}/ToyKitGear/Apps/CharacterDesigner")
        target_link_libraries(LuaActionScan PRIVATE ToyKit)
    endif()

    include(cmake/CharacterAPI.cmake)
    set(character_api_games "")
    if(NOT CMAKE_CROSSCOMPILING)
        collect_character_api_games("${launcher_entries}" "${game_dir}" "${generated_projects}" character_api_games)
    endif()
    set(character_projects ${character_api_games})
    # ゲーム固有のテストは Studio の作品選択に依存させない。
    if(BUILD_TESTING AND NOT TOY_KIT_GAME)
        list(APPEND character_projects StarRelay OniTaiji)
    endif()
    list(REMOVE_DUPLICATES character_projects)
    foreach(game IN LISTS character_projects)
        file(GLOB_RECURSE project_sources CONFIGURE_DEPENDS "${game_dir}/${game}/*.cpp")
        configure_file(cmake/CharacterProject.cpp.in "${GAME_GENERATED_DIR}/${game}Characters.cpp" @ONLY)
        add_library(${game}Project OBJECT EXCLUDE_FROM_ALL ${project_sources}
            "${GAME_GENERATED_DIR}/${game}Characters.cpp")
        target_include_directories(${game}Project PRIVATE "${game_dir}/${game}" "${game_dir}")
        target_link_libraries(${game}Project PRIVATE ToyKit)
        read_project_kind("${game_dir}/${game}/Entry.h" kind)
        if(NOT kind STREQUAL "ToyKit")
            target_link_libraries(${game}Project PRIVATE ToyGen)
        endif()
        use_toylib_pch(${game}Project)
    endforeach()
endif()

if(BUILD_TESTING AND TOY_BUILD_GAMEAPP)
    enable_testing()
    if(NOT TOY_KIT_GAME)
        add_subdirectory(tests)
    endif()
endif()

# ------------------------------------------------------------
# Shader source list
# ------------------------------------------------------------

file(
    GLOB VK_SHADER_SOURCES
    CONFIGURE_DEPENDS
    "${VK_SHADER_SRC_DIR}/*.vert"
    "${VK_SHADER_SRC_DIR}/*.frag"
    "${VK_SHADER_SRC_DIR}/*.comp"
)

set(VK_SHADER_SPV_FILES)
set(VK_SHADER_TARGET --target-env=vulkan1.4 --target-spv=spv1.6)

foreach(SHADER ${VK_SHADER_SOURCES})

    get_filename_component(
        SHADER_NAME
        "${SHADER}"
        NAME
    )

    set(SHADER_INCLUDES)
    if(SHADER_NAME STREQUAL "WeatherDome.frag")
        list(APPEND SHADER_INCLUDES "${VK_SHADER_SRC_DIR}/StarField.glsl")
    endif()

    set(
        SPV_FILE
        "${VK_SHADER_SPV_DIR}/${SHADER_NAME}.spv"
    )

    add_custom_command(
        OUTPUT
            "${SPV_FILE}"

        COMMAND
            ${CMAKE_COMMAND}
            -E make_directory
            "${VK_SHADER_SPV_DIR}"

        COMMAND
            "${GLSLC_EXECUTABLE}"
            ${VK_SHADER_TARGET}
            "${SHADER}"
            -o
            "${SPV_FILE}"

        DEPENDS
            "${SHADER}" ${SHADER_INCLUDES}

        COMMENT
            "Compiling Vulkan shader: ${SHADER_NAME}"

        VERBATIM
    )

    list(
        APPEND
        VK_SHADER_SPV_FILES
        "${SPV_FILE}"
    )

endforeach()

# ------------------------------------------------------------
# Vulkan shader target
# ------------------------------------------------------------

add_custom_target(
    VulkanShaders
    DEPENDS
    ${VK_SHADER_SPV_FILES}
)

if(TOY_BUILD_GAMEAPP)
    add_dependencies(${GAME_TARGET} VulkanShaders)
endif()

# ============================================================
# Runtime resources
# ============================================================

set(RUNTIME_RESOURCE_PATHS
    "${TOYLIB_PATH}/Shaders/VK"
    "${TOYKIT_PATH}/Assets"
    "${GAME_PATH}/Settings"
    "${TOYLIB_PATH}/Settings"
    ${GAME_ASSET_PATHS}
)

if(TOY_ENABLE_OPENGL)
    list(APPEND RUNTIME_RESOURCE_PATHS "${TOYLIB_PATH}/Shaders/GL")
endif()

if(TOY_BUILD_STUDIO AND NOT TOY_KIT_GAME)
    list(APPEND RUNTIME_RESOURCE_PATHS "ToyKitGear/Settings")
endif()

function(make_runtime_copy_commands output destination)
    set(commands)
    foreach(resource_path IN LISTS RUNTIME_RESOURCE_PATHS)
        list(APPEND commands
            COMMAND "${CMAKE_COMMAND}" -E copy_directory
                "${CMAKE_SOURCE_DIR}/${resource_path}"
                "${destination}/${resource_path}"
        )
    endforeach()
    set(${output} "${commands}" PARENT_SCOPE)
endfunction()

# ------------------------------------------------------------
# Runtime output directory
#
# Multi-config generators:
#   build/<config>
#
# Single-config generators:
#   build
# ------------------------------------------------------------

if(CMAKE_CONFIGURATION_TYPES)

    set(
        RUNTIME_OUTPUT_DIR
        "${CMAKE_BINARY_DIR}/$<CONFIG>"
    )

else()

    set(
        RUNTIME_OUTPUT_DIR
        "${CMAKE_BINARY_DIR}"
    )

endif()

# ============================================================
# CopyRuntimeResources
#
# Explicit copy-only target.
# This target always runs when invoked.
# ============================================================

# Run even if only a game shader or one of its includes changed.
add_custom_target(ProjectShaders
    COMMAND "${CMAKE_COMMAND}" "-DPROJECT_ROOT=${CMAKE_SOURCE_DIR}"
            "-DRUNTIME_DIR=${RUNTIME_OUTPUT_DIR}" "-DGLSLC_EXECUTABLE=${GLSLC_EXECUTABLE}"
            -P "${CMAKE_SOURCE_DIR}/cmake/BuildProjectShaders.cmake"
    VERBATIM
)
add_dependencies(VulkanShaders ProjectShaders)
if(TOY_BUILD_GAMEAPP AND TOY_DEVELOPMENT_MODE AND NOT TARGET GameFlowDesigner)
    add_custom_target(DevelopmentRoot
        COMMAND "${CMAKE_COMMAND}" "-DROOT=${CMAKE_SOURCE_DIR}" "-DDEST=${RUNTIME_OUTPUT_DIR}"
            -P "${CMAKE_SOURCE_DIR}/cmake/DevelopmentRoot.cmake" VERBATIM)
    add_dependencies(${GAME_TARGET} DevelopmentRoot)
endif()
if(TARGET GameFlowDesigner)
    add_custom_target(GearProjectShaders
        COMMAND "${CMAKE_COMMAND}" "-DPROJECT_ROOT=${CMAKE_SOURCE_DIR}"
            "-DRUNTIME_DIR=${CMAKE_SOURCE_DIR}/Tools" "-DGLSLC_EXECUTABLE=${GLSLC_EXECUTABLE}"
            -P "${CMAKE_SOURCE_DIR}/cmake/BuildProjectShaders.cmake" VERBATIM)
    add_custom_target(StageGear
        COMMAND "${CMAKE_COMMAND}" "-DROOT=${CMAKE_SOURCE_DIR}" "-DDEST=${RUNTIME_OUTPUT_DIR}"
            -P "${CMAKE_SOURCE_DIR}/cmake/StageGear.cmake" VERBATIM)
    add_dependencies(${GAME_TARGET} StageGear)
    add_dependencies(GameFlowDesigner VulkanShaders GearProjectShaders)
    add_dependencies(AssetDesigner VulkanShaders GearProjectShaders)
    add_dependencies(AssetBrowser VulkanShaders GearProjectShaders)
endif()

make_runtime_copy_commands(runtime_copy_commands "${RUNTIME_OUTPUT_DIR}")

add_custom_target(
    CopyRuntimeResources

    ${runtime_copy_commands}

    COMMENT
        "Copying runtime resources to ${RUNTIME_OUTPUT_DIR}"

    VERBATIM
)
# Publish the shader binaries only after glslc has finished, including parallel builds.
add_dependencies(CopyRuntimeResources VulkanShaders)

if(BUILD_TESTING AND TARGET GearDebug)
    add_executable(GearDebugSmoke EXCLUDE_FROM_ALL tests/Smoke/GearDebugSmoke.cpp)
    target_include_directories(GearDebugSmoke PRIVATE tests/Common)
    target_link_libraries(GearDebugSmoke PRIVATE GearDebug)
    add_dependencies(GearDebugSmoke VulkanShaders CopyRuntimeResources)
endif()
if(NOT TOY_BUILD_GAMEAPP)
    return()
endif()

# ============================================================
# Resource copies are fixtures for tests only. Development launches read the source tree.
if(TOY_DEVELOPMENT_MODE)
    add_custom_target(PrepareRun DEPENDS ${GAME_TARGET})
else()
    if(NOT Python3_Interpreter_FOUND)
        message(FATAL_ERROR "Packaging requires Python 3.9 or newer")
    endif()
    if(UNIX AND NOT APPLE)
        set_target_properties(${GAME_TARGET} PROPERTIES BUILD_WITH_INSTALL_RPATH TRUE
            INSTALL_RPATH "$ORIGIN/lib")
    endif()
    add_custom_target(PackageGame
        COMMAND Python3::Interpreter -B "${CMAKE_SOURCE_DIR}/tools/Scripts/package_game.py"
            --projects ${runtime_projects} --binary "$<TARGET_FILE:${GAME_TARGET}>"
            --scanner "$<TARGET_FILE:LuaActionScan>" --output "${RUNTIME_OUTPUT_DIR}/Distribution"
            --backend VK
        DEPENDS ${GAME_TARGET} LuaActionScan VERBATIM)
    add_custom_target(PrepareRun DEPENDS PackageGame)
endif()

if(NOT CMAKE_CROSSCOMPILING)
    add_executable(CharacterAPI tools/Scripts/CharacterAPI.cpp)
    target_link_libraries(CharacterAPI PRIVATE ToyKit)
    if(TARGET ToyGen)
        target_link_libraries(CharacterAPI PRIVATE ToyGen)
    endif()
    configure_character_api("${character_api_games}" "${game_dir}")
    if(TOY_BUILD_STUDIO AND NOT TOY_KIT_GAME)
        add_dependencies(${GAME_TARGET} GenerateCharacterAPI)
        add_dependencies(CopyRuntimeResources GenerateCharacterAPI)
    else()
        if(NOT BUILD_TESTING)
            set_property(TARGET CharacterAPI PROPERTY EXCLUDE_FROM_ALL TRUE)
        endif()
    endif()
endif()

if(BUILD_TESTING)
    if(TARGET StudioDocuments)
        add_executable(BehaviorProjectTests tests/Smoke/BehaviorProjectTests.cpp)
        target_include_directories(BehaviorProjectTests PRIVATE tests/Common)
        target_link_libraries(BehaviorProjectTests PRIVATE StudioDocuments StarRelayProject)
        add_test(NAME BehaviorProjectTests COMMAND BehaviorProjectTests WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
    endif()
    add_executable(EventRegistryTests tests/Smoke/EventRegistryTests.cpp)
    target_include_directories(EventRegistryTests PRIVATE tests/Common)
    target_link_libraries(EventRegistryTests PRIVATE ToyKit)
    add_test(NAME EventRegistryTests COMMAND EventRegistryTests)

    add_executable(PhaseControllerTests tests/Smoke/PhaseControllerTests.cpp)
    target_include_directories(PhaseControllerTests PRIVATE tests/Common)
    target_link_libraries(PhaseControllerTests PRIVATE ToyKit)
    add_test(NAME PhaseControllerTests COMMAND PhaseControllerTests WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")

    add_executable(CharacterRuntimeTests tests/Smoke/CharacterRuntimeTests.cpp)
    target_include_directories(CharacterRuntimeTests PRIVATE tests/Common)
    target_link_libraries(CharacterRuntimeTests PRIVATE ToyKit)
    add_test(NAME CharacterRuntimeTests COMMAND CharacterRuntimeTests
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
endif()

if(BUILD_TESTING AND TARGET StarRelayProject)
    # 実アプリの起動、ゲームの操作、Designer 連携をそれぞれ独立して検証する。
    set(relay_smokes StarRelaySmoke StarRelayAppSmoke)
    foreach(target IN LISTS relay_smokes)
        add_executable(${target} EXCLUDE_FROM_ALL tests/Smoke/${target}.cpp)
        target_link_libraries(${target} PRIVATE StarRelayProject ToyKit)
        target_include_directories(${target} PRIVATE tests/Common)
        add_dependencies(${target} CopyRuntimeResources)
    endforeach()
    if(TARGET StudioDocuments)
        add_executable(DesignerPreviewSmoke EXCLUDE_FROM_ALL tests/Smoke/DesignerRuntime.cpp)
        target_link_libraries(DesignerPreviewSmoke PRIVATE StudioDocuments StarRelayProject GearEditor)
        target_include_directories(DesignerPreviewSmoke PRIVATE tests/Common)
        add_dependencies(DesignerPreviewSmoke CopyRuntimeResources)
    endif()
    if(TOY_KIT_GAME)
        set_property(TARGET ${relay_smokes} PROPERTY EXCLUDE_FROM_ALL FALSE)
        set(relay_backends VK)
        if(TOY_ENABLE_OPENGL)
            list(APPEND relay_backends GL)
        endif()
        foreach(backend IN LISTS relay_backends)
            add_test(NAME StarRelayAppSmoke-${backend} COMMAND StarRelayAppSmoke ${backend}
                WORKING_DIRECTORY "$<TARGET_FILE_DIR:StarRelayAppSmoke>")
            set_tests_properties(StarRelayAppSmoke-${backend} PROPERTIES RUN_SERIAL TRUE TIMEOUT 45)
            foreach(result clear timeout)
                add_test(NAME StarRelay-${backend}-${result}
                    COMMAND StarRelaySmoke ${backend} --${result}
                    WORKING_DIRECTORY "$<TARGET_FILE_DIR:StarRelaySmoke>")
                set_tests_properties(StarRelay-${backend}-${result} PROPERTIES RUN_SERIAL TRUE TIMEOUT 45)
            endforeach()
        endforeach()
    endif()
endif()

if(NOT TOY_KIT_GAME)
# 描画環境と OniTaiji の素材を使う任意の統合テスト。通常の CTest には含めない。
if(BUILD_TESTING)
    add_executable(ToyLuaPreviewSmoke EXCLUDE_FROM_ALL tests/Smoke/ToyLuaPreviewSmoke.cpp
        Studio/ToyLua/ToyPreview.cpp Studio/ToyLua/Runtime.cpp)
    target_include_directories(ToyLuaPreviewSmoke PRIVATE tests/Common Studio)
    target_link_libraries(ToyLuaPreviewSmoke PRIVATE ToyLib ToyKitLua SDL3_image::SDL3_image SDL3_ttf::SDL3_ttf)
    add_dependencies(ToyLuaPreviewSmoke VulkanShaders CopyRuntimeResources)

    add_executable(PrimitiveSmoke EXCLUDE_FROM_ALL tests/Smoke/PrimitiveSmoke.cpp)
    target_include_directories(PrimitiveSmoke PRIVATE tests/Common)
    target_link_libraries(PrimitiveSmoke PRIVATE ToyLib)
    add_dependencies(PrimitiveSmoke VulkanShaders CopyRuntimeResources)

    add_executable(ToyGenPrimitiveSmoke EXCLUDE_FROM_ALL tests/Smoke/ToyGenPrimitiveSmoke.cpp)
    target_include_directories(ToyGenPrimitiveSmoke PRIVATE tests/Common)
    target_link_libraries(ToyGenPrimitiveSmoke PRIVATE ToyGen ToyLib)
    add_dependencies(ToyGenPrimitiveSmoke VulkanShaders CopyRuntimeResources)

    add_executable(KitPrimitiveSmoke EXCLUDE_FROM_ALL tests/Smoke/KitPrimitiveSmoke.cpp)
    target_include_directories(KitPrimitiveSmoke PRIVATE tests/Common)
    target_link_libraries(KitPrimitiveSmoke PRIVATE ToyKit)
    add_dependencies(KitPrimitiveSmoke VulkanShaders CopyRuntimeResources)

    add_executable(MaterialSmoke EXCLUDE_FROM_ALL tests/Smoke/MaterialSmoke.cpp)
    target_include_directories(MaterialSmoke PRIVATE tests/Common)
    target_link_libraries(MaterialSmoke PRIVATE ToyLib)
    add_dependencies(MaterialSmoke VulkanShaders CopyRuntimeResources)

    add_executable(UploadSmoke EXCLUDE_FROM_ALL tests/Smoke/UploadSmoke.cpp)
    target_include_directories(UploadSmoke PRIVATE tests/Common)
    target_link_libraries(UploadSmoke PRIVATE ToyLib)
    add_dependencies(UploadSmoke VulkanShaders CopyRuntimeResources)

    add_executable(OverlaySmoke EXCLUDE_FROM_ALL tests/Smoke/OverlaySmoke.cpp)
    target_include_directories(OverlaySmoke PRIVATE tests/Common)
    target_link_libraries(OverlaySmoke PRIVATE GearDebug GearEditor)
    add_dependencies(OverlaySmoke VulkanShaders CopyRuntimeResources)

    if(TARGET StudioDocuments)
        add_executable(OniTaijiEventSmoke EXCLUDE_FROM_ALL tests/Smoke/OniTaijiEventSmoke.cpp)
        target_link_libraries(OniTaijiEventSmoke PRIVATE OniTaijiProject ToyKit)
        target_include_directories(OniTaijiEventSmoke PRIVATE tests/Common)
        add_dependencies(OniTaijiEventSmoke VulkanShaders CopyRuntimeResources)

        add_executable(AssetDesignerSmoke EXCLUDE_FROM_ALL tests/Smoke/AssetDesignerSmoke.cpp)
        target_sources(AssetDesignerSmoke PRIVATE ${asset_editors})
        target_link_libraries(AssetDesignerSmoke PRIVATE StudioDocuments GearEditor)
        target_include_directories(AssetDesignerSmoke PRIVATE tests/Common Studio)
        add_dependencies(AssetDesignerSmoke VulkanShaders CopyRuntimeResources)

        add_executable(GameplaySmoke EXCLUDE_FROM_ALL tests/Smoke/GameplaySmoke.cpp
            tests/Smoke/CharacterWorkflow.cpp)
        target_link_libraries(GameplaySmoke PRIVATE StarRelayProject OniTaijiProject StudioDocuments GearEditor)
        target_include_directories(GameplaySmoke PRIVATE tests/Common)
        add_custom_target(CopyFieldSmoke
            COMMAND ${CMAKE_COMMAND} -E copy_directory
                "${CMAKE_CURRENT_SOURCE_DIR}/tests/Smoke/FieldSmoke"
                "${RUNTIME_OUTPUT_DIR}/Game/OniTaiji/KitGear/Scenes/FieldSmoke"
            VERBATIM)
        add_dependencies(CopyFieldSmoke CopyRuntimeResources)
        add_dependencies(GameplaySmoke VulkanShaders CopyFieldSmoke)
    endif()
endif()

# ランチャーに登録せず、生成したゲームと Studio データをビルド先で確認する。
if(BUILD_TESTING)
    include(cmake/NewGame.cmake)
    set(starter_fixture "${CMAKE_BINARY_DIR}/Fixtures/StarterFixture")
    toykit_starter(StarterFixture "${starter_fixture}")
    add_executable(StarterSmoke EXCLUDE_FROM_ALL tests/Smoke/StarterSmoke.cpp "${starter_fixture}/GameApp.cpp")
    target_include_directories(StarterSmoke PRIVATE tests/Common "${starter_fixture}")
    target_link_libraries(StarterSmoke PRIVATE ToyKit)
    add_dependencies(StarterSmoke VulkanShaders CopyRuntimeResources)
endif()

if(BUILD_TESTING)
    add_executable(PointComputeSmoke EXCLUDE_FROM_ALL tests/Smoke/PointComputeSmoke.cpp)
    target_include_directories(PointComputeSmoke PRIVATE tests/Common)
    target_link_libraries(PointComputeSmoke PRIVATE ToyGen ToyLib)
    target_compile_definitions(PointComputeSmoke PRIVATE "$<$<CONFIG:Debug>:TOY_TEST_REFLECTION=1>")
    add_custom_target(PointComputeFixture
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${RUNTIME_OUTPUT_DIR}/Fixtures"
        COMMAND "${GLSLC_EXECUTABLE}" ${VK_SHADER_TARGET}
                "${CMAKE_SOURCE_DIR}/tests/fixtures/PointStep.comp"
                -o "${RUNTIME_OUTPUT_DIR}/Fixtures/PointStep.comp.spv"
        VERBATIM)
    add_dependencies(PointComputeSmoke VulkanShaders CopyRuntimeResources PointComputeFixture)
endif()

if(BUILD_TESTING)
    add_executable(FirstLightSmoke EXCLUDE_FROM_ALL tests/Smoke/FirstLightSmoke.cpp)
    target_include_directories(FirstLightSmoke PRIVATE tests/Common)
    target_link_libraries(FirstLightSmoke PRIVATE ToyGen ToyLib)
    add_custom_target(FirstLightFixture
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${RUNTIME_OUTPUT_DIR}/Fixtures/FirstLight"
        COMMAND "${GLSLC_EXECUTABLE}" ${VK_SHADER_TARGET}
                "${CMAKE_SOURCE_DIR}/Game/FirstLight/Shaders/VK/Galaxy.comp"
                -o "${RUNTIME_OUTPUT_DIR}/Fixtures/FirstLight/Galaxy.comp.spv"
        VERBATIM)
    add_dependencies(FirstLightSmoke VulkanShaders CopyRuntimeResources FirstLightFixture)
endif()

if(BUILD_TESTING)
    add_executable(ShaderReflectionTests tests/ToyLib/ShaderReflectionTests.cpp
        "$<$<NOT:$<CONFIG:Debug>>:ToyLib/src/Render/VK/Pipeline/ShaderValidation.cpp>"
        "$<$<NOT:$<CONFIG:Debug>>:ToyLib/src/Render/VK/Pipeline/ShaderReflection.cpp>")
    target_include_directories(ShaderReflectionTests PRIVATE tests/Common ToyLib/src/Render/VK/Pipeline)
    target_compile_definitions(ShaderReflectionTests PRIVATE TOY_SHADER_REFLECTION=1)
    target_link_libraries(ShaderReflectionTests PRIVATE ToyLib)
    add_custom_target(ReflectionFixture
        COMMAND "${GLSLC_EXECUTABLE}" ${VK_SHADER_TARGET} -O
                "${CMAKE_SOURCE_DIR}/tests/fixtures/PointStep.comp"
                -o "${CMAKE_CURRENT_BINARY_DIR}/Stripped.spv"
        VERBATIM)
    add_dependencies(ShaderReflectionTests VulkanShaders ReflectionFixture PointComputeFixture FirstLightFixture)
    add_test(NAME ShaderSelectionTests COMMAND "${CMAKE_COMMAND}"
        "-DGLSLC_EXECUTABLE=${GLSLC_EXECUTABLE}" -P "${CMAKE_SOURCE_DIR}/tests/ShaderSelection.cmake")
    add_test(NAME ShaderReflectionTests COMMAND ShaderReflectionTests
        "${VK_SHADER_SPV_DIR}/" "${RUNTIME_OUTPUT_DIR}/Fixtures/")
endif()

endif() # NOT TOY_KIT_GAME

if(BUILD_TESTING AND TOY_CHARACTER_PROFILE AND NOT TOY_KIT_GAME)
    add_executable(CharacterBench EXCLUDE_FROM_ALL tests/Smoke/CharacterBench.cpp)
    target_link_libraries(CharacterBench PRIVATE OniTaijiProject)
    target_compile_definitions(CharacterBench PRIVATE TOY_CHARACTER_PROFILE)
    target_include_directories(CharacterBench PRIVATE tests/Common)
    target_link_libraries(CharacterBench PRIVATE ToyKit)
    add_dependencies(CharacterBench CopyRuntimeResources)
endif()
