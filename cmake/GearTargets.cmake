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
endif()
add_library(GearImGui STATIC ${IMGUI_SOURCES})
target_include_directories(GearImGui PUBLIC
    "${IMGUI_DIR}" "${IMGUI_DIR}/backends" "${IMGUI_DIR}/misc/cpp")
target_link_libraries(GearImGui PRIVATE SDL3::SDL3 Vulkan::Vulkan)
if(MSVC)
    target_compile_options(GearImGui PRIVATE /utf-8)
endif()

function(add_gear_library target)
    file(GLOB_RECURSE sources CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/ToyKitGear/src/${target}/*.cpp")
    add_library(${target} STATIC ${sources})
    target_include_directories(${target} PUBLIC "${CMAKE_SOURCE_DIR}/ToyKitGear/include")
    target_link_libraries(${target} PUBLIC ${ARGN})
    use_toylib_pch(${target})
endfunction()

add_gear_library(GearUI ToyLib GearImGui)
if(TOY_BUILD_GAMEAPP OR TOY_BUILD_GEAR_DEBUG)
    add_gear_library(GearDebug ToyKit GearUI)
endif()
if(TOY_BUILD_GAMEAPP AND NOT TOY_KIT_GAME)
    add_gear_library(GearEditor ToyKit GearUI)
endif()
