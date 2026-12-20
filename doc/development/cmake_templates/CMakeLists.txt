cmake_minimum_required(VERSION 3.15)

project(GameApp)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ============================================================
# Project paths
# ============================================================

set(TOYLIB_PATH ToyLib)
set(TOYKIT_PATH ToyKit)
set(GAME_PATH   Game)

# ============================================================
# Windows / vcpkg settings
# ============================================================

if(WIN32)
    if(NOT DEFINED ENV{VCPKG_ROOT})
        message(FATAL_ERROR "環境変数 VCPKG_ROOT が設定されていません。vcpkg のインストール先を設定してください。")
    endif()

    file(TO_CMAKE_PATH "$ENV{VCPKG_ROOT}" VCPKG_ROOT)
    set(VCPKG_TRIPLET "x64-windows")

    set(VCPKG_INC_DIR
        "${VCPKG_ROOT}/installed/${VCPKG_TRIPLET}/include"
    )

    set(VCPKG_LIB_DIR
        "${VCPKG_ROOT}/installed/${VCPKG_TRIPLET}/lib"
    )

    set(VCPKG_BIN_DIR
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
#
# Windows:
#   vcpkg
#
# Linux:
#   apt / system Vulkan SDK
#
# macOS:
#   MoltenVK + Vulkan loader / headers
#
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
    # 分離中は移動した実装も従来どおり ToyKit でビルドする。
    "${CMAKE_SOURCE_DIR}/ToyKitGear/src/*.cpp"
)

# Game
file(
    GLOB_RECURSE GAME_SOURCES
    CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/${GAME_PATH}/*.cpp"
    "${CMAKE_SOURCE_DIR}/Studio/Launcher/*.cpp"
)

# Dear ImGui (Studio の起動画面・開発ツールが使う)
set(IMGUI_DIR "${CMAKE_SOURCE_DIR}/ToyKitGear/External/imgui")
set(
    IMGUI_SOURCES
    "${IMGUI_DIR}/imgui.cpp"
    "${IMGUI_DIR}/imgui_draw.cpp"
    "${IMGUI_DIR}/imgui_tables.cpp"
    "${IMGUI_DIR}/imgui_widgets.cpp"
    "${IMGUI_DIR}/backends/imgui_impl_vulkan.cpp"
    "${IMGUI_DIR}/backends/imgui_impl_sdl3.cpp"
    "${IMGUI_DIR}/backends/imgui_impl_sdlrenderer3.cpp"
    "${IMGUI_DIR}/misc/cpp/imgui_stdlib.cpp"
)
if(TOY_ENABLE_OPENGL)
    list(APPEND IMGUI_SOURCES "${IMGUI_DIR}/backends/imgui_impl_opengl3.cpp")
else()
    list(FILTER TOYLIB_SOURCES EXCLUDE REGEX "/(Render/GL/|Asset/Geometry/GL/|Graphics/Effect/GLParticleBackend[.]cpp$)")
endif()


set(
    SOURCES
    ${IMGUI_SOURCES}
    ${TOYLIB_SOURCES}
    ${TOYKIT_SOURCES}
    ${GAME_SOURCES}
)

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
# Game executable
# ============================================================

add_executable(
    ${PROJECT_NAME}
    ${SOURCES}
)

# 開発中はソースのルートを作業ディレクトリにして起動する
set_target_properties(
    ${PROJECT_NAME}
    PROPERTIES
    VS_DEBUGGER_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
)

# macOS: 起動画面のタイトルバーの設定 (Objective-C++)
if(APPLE)
    enable_language(OBJCXX)
    set(MAC_WINDOW_SOURCE "${CMAKE_SOURCE_DIR}/Studio/Launcher/MacWindow.mm")
    target_sources(${PROJECT_NAME} PRIVATE "${MAC_WINDOW_SOURCE}")
    set_source_files_properties("${MAC_WINDOW_SOURCE}" PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
    target_link_libraries(${PROJECT_NAME} PRIVATE "-framework AppKit")
endif()

# ============================================================
# Include directories
# ============================================================

target_include_directories(
    ${PROJECT_NAME}
    PRIVATE
    "${CMAKE_SOURCE_DIR}/${TOYLIB_PATH}/include"
    "${CMAKE_SOURCE_DIR}/${TOYLIB_PATH}/External"
    "${IMGUI_DIR}"
    "${IMGUI_DIR}/backends"
    "${IMGUI_DIR}/misc/cpp"
    "${CMAKE_SOURCE_DIR}/${TOYKIT_PATH}/include"
    "${CMAKE_SOURCE_DIR}/ToyKitGear/include"
    "${CMAKE_SOURCE_DIR}/Studio"
    "${CMAKE_SOURCE_DIR}/${GAME_PATH}"
)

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
        ${PROJECT_NAME}
        PRIVATE
        "${VCPKG_INC_DIR}"
    )

    target_link_libraries(
        ${PROJECT_NAME}
        PRIVATE
        ${TOY_GL_LIBRARIES}
        Vulkan::Vulkan
        SDL3::SDL3
        SDL3_image::SDL3_image
        SDL3_ttf::SDL3_ttf
        OpenAL::OpenAL
        stb_vorbis
    )

    target_compile_definitions(
        ${PROJECT_NAME}
        PRIVATE
        SDL_MAIN_HANDLED
    )

    if(MSVC)

        target_compile_options(
            ${PROJECT_NAME}
            PRIVATE
            /utf-8
            /MP
        )

        target_link_options(
            ${PROJECT_NAME}
            PRIVATE
            /SUBSYSTEM:CONSOLE
        )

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
        "${VCPKG_BIN_DIR}/z.dll"
        "${VCPKG_BIN_DIR}/SDL3_ttf.dll"

        "${VCPKG_BIN_DIR}/fmt.dll"

        "${VCPKG_BIN_DIR}/freetype.dll"
        "${VCPKG_BIN_DIR}/bz2.dll"

        "${VCPKG_BIN_DIR}/openal32.dll"
    )

    foreach(dll ${DLL_FILES})

        if(EXISTS "${dll}")

            add_custom_command(
                TARGET ${PROJECT_NAME}
                POST_BUILD

                COMMAND
                    ${CMAKE_COMMAND}
                    -E copy_if_different
                    "${dll}"
                    "$<TARGET_FILE_DIR:${PROJECT_NAME}>"

                COMMENT
                    "Copying ${dll}"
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
        ${PROJECT_NAME}
        PRIVATE
        ${TOY_GL_LIBRARIES}
        Vulkan::Vulkan
        SDL3::SDL3
        SDL3_image::SDL3_image
        SDL3_ttf::SDL3_ttf
        OpenAL::OpenAL
        stb_vorbis
    )

    target_compile_definitions(
        ${PROJECT_NAME}
        PRIVATE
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
        ${PROJECT_NAME}
        PRIVATE

        /opt/homebrew/include
        /usr/local/include

        ${OPENAL_INCLUDE_DIR}
        ${MPG123_INCLUDE_DIR}
    )

    target_link_libraries(
        ${PROJECT_NAME}
        PRIVATE

        ${TOY_GL_LIBRARIES}
        Vulkan::Vulkan

        SDL3::SDL3
        SDL3_image::SDL3_image
        SDL3_ttf::SDL3_ttf

        stb_vorbis

        ${OPENAL_LIBRARY}
    )

    set_target_properties(
        ${PROJECT_NAME}

        PROPERTIES

        BUILD_WITH_INSTALL_RPATH TRUE

        INSTALL_RPATH
        "@executable_path/../lib;/opt/homebrew/lib;/usr/local/lib"
    )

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

    # vcpkg shaderc
    #
    # $VCPKG_ROOT/installed/x64-windows/tools/shaderc/glslc.exe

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

    # Homebrew
    #
    # Apple Silicon:
    #   /opt/homebrew/bin/glslc
    #
    # Intel:
    #   /usr/local/bin/glslc

    find_program(
        GLSLC_EXECUTABLE

        NAMES
        glslc

        HINTS
        /opt/homebrew/bin
        /usr/local/bin
    )

else()

    # Linux / apt / system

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
        --target-env=vulkan1.4 --target-spv=spv1.6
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

# GameApp build requires shaders
add_dependencies(
    ${PROJECT_NAME}
    VulkanShaders
)

# ============================================================
# Resource copy
# ============================================================

set(SHADER_PATH "${TOYLIB_PATH}/Shaders")
if(NOT TOY_ENABLE_OPENGL)
    string(APPEND SHADER_PATH "/VK")
endif()
set(
    SOURCE_SHADER_DIR
    "${CMAKE_SOURCE_DIR}/${SHADER_PATH}"
)

set(
    SOURCE_KITASSET_DIR
    "${CMAKE_SOURCE_DIR}/${TOYKIT_PATH}/Assets"
)

set(
    SOURCE_ASSET_DIR
    "${CMAKE_SOURCE_DIR}/${GAME_PATH}/Assets"
)

set(
    SOURCE_SETTINGS_DIR
    "${CMAKE_SOURCE_DIR}/${GAME_PATH}/Settings"
)

set(
    SOURCE_SYSSETTINGS_DIR
    "${CMAKE_SOURCE_DIR}/${TOYLIB_PATH}/Settings"
)

# ------------------------------------------------------------
# Shaders
# ------------------------------------------------------------

add_custom_command(
    TARGET ${PROJECT_NAME}
    POST_BUILD

    COMMAND
    ${CMAKE_COMMAND}
    -E copy_directory
    "${SOURCE_SHADER_DIR}"
    "$<TARGET_FILE_DIR:${PROJECT_NAME}>/${SHADER_PATH}"

    COMMENT
    "Copying Shaders to $<TARGET_FILE_DIR:${PROJECT_NAME}>/${SHADER_PATH}"
)

# ------------------------------------------------------------
# ToyKit Assets
# ------------------------------------------------------------

add_custom_command(
    TARGET ${PROJECT_NAME}
    POST_BUILD

    COMMAND
    ${CMAKE_COMMAND}
    -E copy_directory
    "${SOURCE_KITASSET_DIR}"
    "$<TARGET_FILE_DIR:${PROJECT_NAME}>/${TOYKIT_PATH}/Assets"

    COMMENT
    "Copying ToyKit Assets to $<TARGET_FILE_DIR:${PROJECT_NAME}>/${TOYKIT_PATH}/Assets"
)

# ------------------------------------------------------------
# Game Assets
# ------------------------------------------------------------

add_custom_command(
    TARGET ${PROJECT_NAME}
    POST_BUILD

    COMMAND
    ${CMAKE_COMMAND}
    -E copy_directory
    "${SOURCE_ASSET_DIR}"
    "$<TARGET_FILE_DIR:${PROJECT_NAME}>/${GAME_PATH}/Assets"

    COMMENT
    "Copying Assets to $<TARGET_FILE_DIR:${PROJECT_NAME}>/${GAME_PATH}/Assets"
)

# ------------------------------------------------------------
# Game Settings
# ------------------------------------------------------------

add_custom_command(
    TARGET ${PROJECT_NAME}
    POST_BUILD

    COMMAND
    ${CMAKE_COMMAND}
    -E copy_directory
    "${SOURCE_SETTINGS_DIR}"
    "$<TARGET_FILE_DIR:${PROJECT_NAME}>/${GAME_PATH}/Settings"

    COMMENT
    "Copying Settings to $<TARGET_FILE_DIR:${PROJECT_NAME}>/${GAME_PATH}/Settings"
)

# ------------------------------------------------------------
# ToyLib Settings
# ------------------------------------------------------------

add_custom_command(
    TARGET ${PROJECT_NAME}
    POST_BUILD

    COMMAND
    ${CMAKE_COMMAND}
    -E copy_directory
    "${SOURCE_SYSSETTINGS_DIR}"
    "$<TARGET_FILE_DIR:${PROJECT_NAME}>/${TOYLIB_PATH}/Settings"

    COMMENT
    "Copying System Settings to $<TARGET_FILE_DIR:${PROJECT_NAME}>/${TOYLIB_PATH}/Settings"
)