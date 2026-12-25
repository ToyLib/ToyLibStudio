function(add_regression_tests module dependency)
    set(target "${module}Tests")
    set(declarations "")
    set(cases "")
    set(sources "")
    foreach(name IN LISTS ARGN)
        list(APPEND sources "${module}/${name}Tests.cpp")
        string(APPEND declarations "void Run${name}Tests();\n")
        string(APPEND cases "        run(\"${name}\", tests::Run${name}Tests);\n")
    endforeach()
    set(main "${CMAKE_CURRENT_BINARY_DIR}/${target}Main.cpp")
    configure_file(Common/TestMain.cpp.in "${main}" @ONLY)
    add_executable(${target} "${main}" ${sources})
    target_include_directories(${target} PRIVATE Common)
    target_link_libraries(${target} PRIVATE ${dependency})
    use_toylib_pch(${target})
    foreach(name IN LISTS ARGN)
        add_test(NAME ${name}Tests COMMAND ${target} ${name}
                 WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")
    endforeach()
endfunction()

add_regression_tests(ToyLib ToyLib Runtime Render Primitive Gltf Input Actor Physics UI)
add_regression_tests(ToyKit ToyKit Scene SceneCapture Character Behavior LuaEngine Sensor LockOn Hud)
target_link_libraries(ToyKitTests PRIVATE ToyKitLua)
add_executable(ProjectileBenchmark EXCLUDE_FROM_ALL ToyKit/ProjectileBenchmark.cpp)
target_link_libraries(ProjectileBenchmark PRIVATE ToyKit)
set_tests_properties(LuaEngineTests PROPERTIES TIMEOUT 10)
if(TARGET GearDebug)
    add_regression_tests(GearDebug GearDebug CameraDiagram)
endif()
if(NOT TOY_BUILD_GAMEAPP)
    return()
endif()
add_regression_tests(Gear GearEditor SceneEditor HudEditor Layout Text)
target_link_libraries(GearTests PRIVATE GearDebug)
add_regression_tests(Launcher ToyGen ActiveGames LaunchMode)
target_sources(LauncherTests PRIVATE ../Studio/Launcher/Launcher.cpp
    ../Studio/ToyLua/ToyPreview.cpp ../Studio/ToyLua/Runtime.cpp)
target_include_directories(LauncherTests PRIVATE "${CMAKE_SOURCE_DIR}/Studio" "${LUA_DIR}")
target_link_libraries(LauncherTests PRIVATE GearDebug GearEditor StarRelayProject)
if(TARGET StudioDocuments)
    add_executable(ConcurrentSaveTests Studio/ConcurrentSave.cpp)
    target_link_libraries(ConcurrentSaveTests PRIVATE ToyKit)
    add_test(NAME ConcurrentSaveTests COMMAND ConcurrentSaveTests)
    set_tests_properties(ConcurrentSaveTests PROPERTIES TIMEOUT 15 RUN_SERIAL TRUE)
    add_regression_tests(Studio StudioDocuments AssetBrowser GearConfig CharacterDesigner Scenario Environment Standalone)
    target_link_libraries(StudioTests PRIVATE GearEditor)
    target_include_directories(StudioTests PRIVATE "${LUA_DIR}")
endif()
add_regression_tests(Game ToyKit OniTaiji StarRelay StarRelayRaw)
target_sources(GameTests PRIVATE $<TARGET_OBJECTS:StarRelayProject> $<TARGET_OBJECTS:OniTaijiProject>)

add_executable(StarRelayRawSmoke EXCLUDE_FROM_ALL Smoke/StarRelayRawSmoke.cpp
    ../Game/StarRelayRaw/GameApp.cpp)
target_link_libraries(StarRelayRawSmoke PRIVATE ToyLib)

add_test(NAME ActiveCharacterAPI COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_SOURCE_DIR}/ActiveCharacterAPI.cmake")
add_test(NAME ActiveGamesXcode COMMAND "${CMAKE_COMMAND}" -P "${CMAKE_CURRENT_SOURCE_DIR}/ActiveGamesXcode.cmake")
add_test(NAME ProjectShaders COMMAND "${CMAKE_COMMAND}" "-DGLSLC_EXECUTABLE=${GLSLC_EXECUTABLE}"
    -P "${CMAKE_CURRENT_SOURCE_DIR}/ProjectShaders.cmake")

add_executable(ManualSmoke Smoke/ManualSmoke.cpp)
target_include_directories(ManualSmoke PRIVATE Common)
target_link_libraries(ManualSmoke PRIVATE ToyLib)
add_test(NAME ManualRound COMMAND ManualSmoke)

# Keep Python optional for normal game builds.
if(Python3_Interpreter_FOUND)
    add_test(NAME GearTranslationAudit
        COMMAND Python3::Interpreter -B "${CMAKE_CURRENT_SOURCE_DIR}/Gear/translation_audit.py")
    set(manual_dir "${CMAKE_CURRENT_BINARY_DIR}/manual")
    set(manual_docs "${CMAKE_CURRENT_SOURCE_DIR}/../doc")
    set(manual_tools "${CMAKE_CURRENT_SOURCE_DIR}/../tools/Scripts")
    set_property(TARGET LuaActionScan PROPERTY EXCLUDE_FROM_ALL FALSE)
    add_test(NAME BehaviorInventory
        COMMAND Python3::Interpreter "${manual_tools}/behavior_inventory.py"
                --scanner "$<TARGET_FILE:LuaActionScan>"
                --output "${CMAKE_BINARY_DIR}/behavior-dependencies.json")
    add_test(NAME BehaviorAuditFailures
        COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/Studio/behavior_audit.py"
                "$<TARGET_FILE:LuaActionScan>")
    foreach(game IN ITEMS StarRelay OniTaiji)
        add_test(NAME BehaviorDistribution${game}
            COMMAND Python3::Interpreter -B "${manual_tools}/behavior_distribution.py"
                    --game "${game}" --scanner "$<TARGET_FILE:LuaActionScan>"
                    --output "${CMAKE_BINARY_DIR}/${game}-behavior-manifest.json")
    endforeach()
    add_test(NAME BehaviorDistributionFailures
        COMMAND Python3::Interpreter -B "${CMAKE_CURRENT_SOURCE_DIR}/Studio/behavior_distribution_test.py"
                "$<TARGET_FILE:LuaActionScan>")
    add_test(NAME GearStaging
        COMMAND Python3::Interpreter -B "${CMAKE_CURRENT_SOURCE_DIR}/Studio/gear_staging_test.py"
                "${CMAKE_COMMAND}")
    add_test(NAME GamePackageResources
        COMMAND Python3::Interpreter -B "${CMAKE_CURRENT_SOURCE_DIR}/Studio/package_game_test.py"
                "$<TARGET_FILE:LuaActionScan>")
    set(manual_sources "")
    foreach(chapter 01 02 03 04 05 06 07 08 09 10 11 12 13 Kit01 Kit02 Kit03 Kit04 Meadow SignalTap SphereDemo)
        list(APPEND manual_sources "${manual_dir}/${chapter}.cpp")
    endforeach()
    file(GLOB manual_chapters "${manual_docs}/reference/toylib/[0-9]*.md")
    file(GLOB manual_kit_chapters "${manual_docs}/reference/toykit/0[1-4]-*.md")
    add_custom_command(OUTPUT ${manual_sources} "${manual_dir}/Meadow.h" "${manual_dir}/SignalTap.h" "${manual_dir}/SphereDemo.h"
        COMMAND Python3::Interpreter "${manual_tools}/manual_examples.py" "${manual_dir}"
        DEPENDS "${manual_tools}/manual_examples.py" ${manual_chapters} ${manual_kit_chapters}
                "${manual_docs}/toykit/character-workflow.md"
                "${manual_docs}/toykit/signal-tap.md" "${manual_docs}/toygen/README.md"
        VERBATIM)
    add_library(ManualExamples OBJECT EXCLUDE_FROM_ALL ${manual_sources})
    target_link_libraries(ManualExamples PRIVATE GearDebug GearEditor ToyGen)
    add_test(NAME ManualLinks COMMAND Python3::Interpreter "${manual_tools}/manual_links.py")
    add_test(NAME ManualIndex COMMAND Python3::Interpreter "${manual_tools}/manual_index.py" --check)
    add_custom_target(ManualCheck)
    add_dependencies(ManualCheck ManualSmoke ManualExamples StarterSmoke StarRelayRawSmoke)
endif()
