# Entry.h で指定したライブラリだけを作品のコンパイルに使う。
if(kit_sources)
    add_library(KitProjects OBJECT ${kit_sources})
    target_link_libraries(KitProjects PRIVATE ToyKit)
    target_include_directories(KitProjects PRIVATE "${game_dir}" "${sandbox_dir}")
    use_toylib_pch(KitProjects)
    target_link_libraries(${GAME_TARGET} PRIVATE KitProjects)
endif()

if(generated_sources)
    add_library(GeneratedProjects OBJECT ${generated_sources})
    target_link_libraries(GeneratedProjects PRIVATE ToyGen ToyLib)
    target_include_directories(GeneratedProjects PRIVATE "${game_dir}" "${sandbox_dir}")
    use_toylib_pch(GeneratedProjects)
    target_link_libraries(${GAME_TARGET} PRIVATE GeneratedProjects)
endif()

if(GAME_SOURCES)
    add_library(GameProjects OBJECT ${GAME_SOURCES})
    target_link_libraries(GameProjects PRIVATE ToyKit ToyGen)
    target_include_directories(GameProjects PRIVATE "${game_dir}" "${sandbox_dir}")
    use_toylib_pch(GameProjects)
    target_link_libraries(${GAME_TARGET} PRIVATE GameProjects)
endif()

if(NOT TOY_BUILD_STUDIO OR TOY_KIT_GAME)
    return()
endif()

# Designer のデータ処理は UI やランチャーを必要としない。
set(studio_root "${CMAKE_SOURCE_DIR}/${TOOLS_PATH}")
set(documents
    "${studio_root}/Common/EventCatalog.cpp"
    "${studio_root}/AssetBrowser/Library.cpp"
    "${studio_root}/CharacterDesigner/Project.cpp"
    "${studio_root}/FlowDesigner/Document.cpp")
add_library(StudioDocuments STATIC ${documents})
# GearUI/Text.h はヘッダーだけで使える
target_include_directories(StudioDocuments PUBLIC "${studio_root}" "${CMAKE_SOURCE_DIR}/ToyKitGear/include")
target_link_libraries(StudioDocuments PUBLIC ToyKit)
use_toylib_pch(StudioDocuments)

target_sources(${GAME_TARGET} PRIVATE "${studio_root}/GearConfig/GearConfig.cpp")
target_link_libraries(${GAME_TARGET} PRIVATE StudioDocuments)
target_compile_definitions(${GAME_TARGET} PRIVATE TOY_STUDIO_LAUNCHER)

# Direct IDE launches of the intermediate binary use the same root as the published tools.
file(GENERATE OUTPUT "${CMAKE_BINARY_DIR}/GearBin/$<CONFIG>/ToyProjectRoot.txt" CONTENT "${CMAKE_SOURCE_DIR}")
function(add_gear_app name entry)
    set(target "${name}Binary")
    add_executable(${target} MACOSX_BUNDLE EXCLUDE_FROM_ALL Studio/Standalone/Main.cpp ${ARGN})
    target_compile_definitions(${target} PRIVATE
        TOOL_HEADER="${entry}/Entry.h" TOOL_ENTRY=${entry})
    target_link_libraries(${target} PRIVATE StudioDocuments GearEditor)
    target_include_directories(${target} PRIVATE "${CMAKE_SOURCE_DIR}/Studio")
    set_target_properties(${target} PROPERTIES XCODE_GENERATE_SCHEME TRUE
        XCODE_SCHEME_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        OUTPUT_NAME "${name}" RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/GearBin/$<CONFIG>"
        MACOSX_BUNDLE_GUI_IDENTIFIER "org.toylib.${name}")
    if(APPLE)
        set(image "$<TARGET_BUNDLE_DIR:${target}>")
    else()
        set(image "$<TARGET_FILE:${target}>")
    endif()
    add_custom_target(${name}
        COMMAND "${CMAKE_COMMAND}" "-DSOURCE=${image}" "-DDEST=${CMAKE_SOURCE_DIR}/Tools"
            "-DLIBRARIES=${DLL_FILES}" -P "${CMAKE_SOURCE_DIR}/cmake/PublishGear.cmake"
        DEPENDS ${target} VERBATIM)
    use_toylib_pch(${target})
endfunction()

add_gear_app(GameFlowDesigner FlowDesigner "${studio_root}/FlowDesigner/Workspace.cpp")

set(asset_editors
    "${studio_root}/AssetDesigner/Workspace.cpp"
    "${studio_root}/CharacterDesigner/CharacterDesigner.cpp"
    "${studio_root}/ObjectDesigner/ObjectDesigner.cpp"
    "${studio_root}/ParticleDesigner/ParticleDesigner.cpp"
    "${studio_root}/ProjectileDesigner/ProjectileDesigner.cpp"
    "${studio_root}/TerrainDesigner/TerrainDesigner.cpp")
add_gear_app(AssetDesigner AssetDesigner ${asset_editors})
add_gear_app(AssetBrowser AssetBrowser "${studio_root}/AssetBrowser/AssetBrowser.cpp")

add_custom_target(GearTools DEPENDS GameFlowDesigner AssetDesigner AssetBrowser)
set_target_properties(GameApp PROPERTIES XCODE_GENERATE_SCHEME TRUE
    XCODE_SCHEME_WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}")
