# ToyGen 専用の作品には ToyKit のインクルードパスを渡さない。
# 新しいゲームは登録不要で GameProjects に入り、両方の API を利用できる。
set(generated_projects BlockCascade DoublePendulum LangtonsAnt Minesweeper
                       OrbHop SandCascade SolarSystem VectorWing)
set(kit_projects StarRelay)
set(kit_sources "")
set(generated_sources "")
foreach(source IN LISTS GAME_SOURCES)
    file(RELATIVE_PATH relative "${CMAKE_SOURCE_DIR}" "${source}")
    string(REGEX MATCH "^[^/]+/([^/]+)/" prefix "${relative}")
    set(project_id "${CMAKE_MATCH_1}")
    if(project_id IN_LIST kit_projects)
        list(APPEND kit_sources "${source}")
    elseif(project_id IN_LIST generated_projects)
        list(APPEND generated_sources "${source}")
    endif()
endforeach()

if(kit_sources)
    list(REMOVE_ITEM GAME_SOURCES ${kit_sources})
    add_library(KitProjects OBJECT ${kit_sources})
    target_link_libraries(KitProjects PRIVATE ToyKit)
    target_include_directories(KitProjects PRIVATE "${game_dir}" "${sandbox_dir}")
    use_toylib_pch(KitProjects)
    target_link_libraries(${GAME_TARGET} PRIVATE KitProjects)
endif()

if(generated_sources)
    list(REMOVE_ITEM GAME_SOURCES ${generated_sources})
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

if(NOT TOY_BUILD_STUDIO OR (TOY_STAR_RELAY_ONLY AND NOT TOY_RELAY_DESIGNER))
    return()
endif()

# Designer のデータ処理は UI やランチャーを必要としない。
set(studio_root "${CMAKE_SOURCE_DIR}/${TOOLS_PATH}")
set(documents
    "${studio_root}/AssetBrowser/Library.cpp"
    "${studio_root}/CharacterDesigner/Project.cpp"
    "${studio_root}/ScenarioDesigner/Document.cpp")
if(TOY_STAR_RELAY_ONLY)
    list(FILTER TOOL_SOURCES INCLUDE REGEX "/CharacterDesigner/")
    list(FILTER documents INCLUDE REGEX "/CharacterDesigner/")
endif()
list(REMOVE_ITEM TOOL_SOURCES ${documents})
add_library(StudioDocuments STATIC ${documents})
target_include_directories(StudioDocuments PUBLIC "${studio_root}")
target_link_libraries(StudioDocuments PUBLIC ToyKit)
use_toylib_pch(StudioDocuments)

add_library(StudioTools OBJECT ${TOOL_SOURCES})
target_include_directories(StudioTools PRIVATE "${CMAKE_SOURCE_DIR}/Studio")
target_link_libraries(StudioTools PRIVATE StudioDocuments GearEditor)
use_toylib_pch(StudioTools)

target_link_libraries(${GAME_TARGET} PRIVATE StudioTools StudioDocuments)
