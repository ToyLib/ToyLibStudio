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
    "${studio_root}/AssetBrowser/Library.cpp"
    "${studio_root}/CharacterDesigner/Project.cpp"
    "${studio_root}/FlowDesigner/Document.cpp")
list(REMOVE_ITEM TOOL_SOURCES ${documents})
add_library(StudioDocuments STATIC ${documents})
# GearUI/Text.h はヘッダーだけで使える
target_include_directories(StudioDocuments PUBLIC "${studio_root}" "${CMAKE_SOURCE_DIR}/ToyKitGear/include")
target_link_libraries(StudioDocuments PUBLIC ToyKit)
use_toylib_pch(StudioDocuments)

set(character_panels
    "${studio_root}/CharacterDesigner/BehaviorDesigner.cpp"
    "${studio_root}/CharacterDesigner/BehaviorScript.cpp"
    "${studio_root}/CharacterDesigner/BehaviorInspector.cpp"
    "${studio_root}/CharacterDesigner/BehaviorGraph.cpp"
    "${studio_root}/CharacterDesigner/RuntimePreview.cpp"
    "${studio_root}/CharacterDesigner/SkillPanel.cpp")
list(REMOVE_ITEM TOOL_SOURCES ${character_panels})
add_library(CharacterDesignerPanels STATIC ${character_panels})
target_link_libraries(CharacterDesignerPanels PUBLIC StudioDocuments GearEditor)
use_toylib_pch(CharacterDesignerPanels)

add_library(StudioTools OBJECT ${TOOL_SOURCES})
target_include_directories(StudioTools PRIVATE "${CMAKE_SOURCE_DIR}/Studio")
target_link_libraries(StudioTools PUBLIC CharacterDesignerPanels)
use_toylib_pch(StudioTools)

target_link_libraries(${GAME_TARGET} PRIVATE StudioTools StudioDocuments)
