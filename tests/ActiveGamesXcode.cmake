cmake_minimum_required(VERSION 3.16)
set(root "${CMAKE_CURRENT_BINARY_DIR}/Active Games Fixture")
set(game "${root}/Game")
set(sandbox "${root}/Sandbox")
file(REMOVE_RECURSE "${sandbox}")
set(config "${root}/ActiveGames.xcconfig")
file(MAKE_DIRECTORY "${game}/First" "${game}/Second/Scenes/UI" "${root}/tools/Editor")
foreach(path IN ITEMS Game/First Game/Second tools/Editor)
    file(WRITE "${root}/${path}/Entry.h" "")
    file(WRITE "${root}/${path}/GameApp.cpp" "")
endforeach()
file(WRITE "${game}/Second/Scenes/UI/Panel.cpp" "")
file(WRITE "${game}/RegisterGame.cpp" "")

function(check_patterns expected)
    execute_process(COMMAND "${CMAKE_COMMAND}" "-DGAME_SOURCE_DIR=${game}"
        "-DTOOL_SOURCE_DIR=${root}/tools" "-DGAME_XCCONFIG=${config}"
        -P "${CMAKE_CURRENT_LIST_DIR}/../cmake/GenerateGameFactories.cmake"
        RESULT_VARIABLE status)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "Pre-action failed")
    endif()
    file(STRINGS "${config}" settings REGEX "^EXCLUDED_SOURCE_FILE_NAMES")
    string(STRIP "${settings}" settings)
    if(NOT settings STREQUAL "EXCLUDED_SOURCE_FILE_NAMES = $(inherited)${expected}")
        message(FATAL_ERROR "Unexpected exclusions: ${settings}")
    endif()
endfunction()

set(all " Game/First/*.cpp Game/Second/*.cpp Game/Second/*/*/*.cpp")
file(REMOVE "${game}/ActiveGames.txt")
check_patterns("${all}")
file(WRITE "${game}/ActiveGames.txt" " Second\r\n")
check_patterns(" Game/First/*.cpp")
file(WRITE "${game}/ActiveGames.txt" "First\nSecond\n")
check_patterns("")

# 同じ作品 ID のまま Entry.h を入れ替えて、生成される初期化処理が宣言に従うことを確認。
function(check_setup plain edited)
    file(WRITE "${game}/${plain}/Entry.h" "// @project ToyKit\n")
    file(WRITE "${game}/${edited}/Entry.h" "")
    set(header "${root}/GameFactories.h")
    execute_process(COMMAND "${CMAKE_COMMAND}" "-DGAME_SOURCE_DIR=${game}"
        "-DTOOL_SOURCE_DIR=${root}/tools" "-DGAME_FACTORIES_HEADER=${header}"
        -P "${CMAKE_CURRENT_LIST_DIR}/../cmake/GenerateGameFactories.cmake"
        RESULT_VARIABLE status)
    if(NOT status EQUAL 0)
        message(FATAL_ERROR "Factory generation failed")
    endif()
    file(READ "${header}" factories)
    if(NOT factories MATCHES "${plain}::VulkanOnly, nullptr, game_entry::${plain}::ProjectMount" OR
       NOT factories MATCHES "${edited}::VulkanOnly, toy::launcher::SetupGame, game_entry::${edited}::ProjectMount" OR
       NOT factories MATCHES "Editor::VulkanOnly, toy::launcher::SetupTool")
        message(FATAL_ERROR "Unexpected setup for ${plain} and ${edited}")
    endif()
endfunction()
check_setup(First Second)
check_setup(Second First)
file(WRITE "${game}/ActiveGames.txt" "")
check_patterns("${all}")

file(MAKE_DIRECTORY "${sandbox}/Trial/Scenes")
file(WRITE "${sandbox}/Trial/Entry.h" "")
file(WRITE "${sandbox}/Trial/Scenes/GameApp.cpp" "")
check_patterns("${all} Sandbox/Trial/*/*.cpp")
file(WRITE "${game}/ActiveGames.txt" "Trial\n")
check_patterns("${all}")
file(MAKE_DIRECTORY "${sandbox}/First")
file(WRITE "${sandbox}/First/Entry.h" "")
execute_process(COMMAND "${CMAKE_COMMAND}" "-DGAME_SOURCE_DIR=${game}"
    "-DTOOL_SOURCE_DIR=${root}/tools" "-DGAME_XCCONFIG=${config}"
    -P "${CMAKE_CURRENT_LIST_DIR}/../cmake/GenerateGameFactories.cmake"
    RESULT_VARIABLE status ERROR_VARIABLE error)
if(status EQUAL 0 OR NOT error MATCHES "Duplicate game or tool ID 'First'")
    message(FATAL_ERROR "Expected a duplicate ID error, got: ${error}")
endif()
