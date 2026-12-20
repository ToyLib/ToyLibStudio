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
add_library(ToyKitImGui STATIC ${IMGUI_SOURCES})
target_include_directories(ToyKitImGui PUBLIC
    "${IMGUI_DIR}" "${IMGUI_DIR}/backends" "${IMGUI_DIR}/misc/cpp")
target_link_libraries(ToyKitImGui PRIVATE SDL3::SDL3 Vulkan::Vulkan)
if(MSVC)
    target_compile_options(ToyKitImGui PRIVATE /utf-8)
endif()

function(add_gear_library target module)
    file(GLOB_RECURSE sources CONFIGURE_DEPENDS "${CMAKE_SOURCE_DIR}/ToyKitGear/src/${module}/*.cpp")
    add_library(${target} STATIC ${sources})
    target_include_directories(${target} PUBLIC "${CMAKE_SOURCE_DIR}/ToyKitGear/include")
    target_link_libraries(${target} PUBLIC ${ARGN})
    use_toylib_pch(${target})
endfunction()

add_gear_library(GearUI GearUI ToyLib ToyKitImGui)
add_gear_library(ToyKitGearDebug GearDebug ToyKit GearUI)
if(TOY_BUILD_GAMEAPP)
    add_gear_library(ToyKitGearEditor GearEditor ToyKit GearUI)
endif()
