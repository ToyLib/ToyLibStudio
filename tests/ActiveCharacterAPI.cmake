cmake_minimum_required(VERSION 3.16)
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/GenerateGameFactories.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/../cmake/CharacterAPI.cmake")

# Exercise the same launcher selection as Studio without touching the user's projects.
set(root "${CMAKE_CURRENT_BINARY_DIR}/Character API Fixture")
set(game "${root}/Game")
foreach(folder IN ITEMS Game/Existing Game/Added Game/Generated Sandbox/Trial tools/Editor)
    file(MAKE_DIRECTORY "${root}/${folder}")
    file(WRITE "${root}/${folder}/Entry.h" "")
endforeach()

function(check_selection selection expected)
    file(WRITE "${game}/ActiveGames.txt" "${selection}")
    collect_launcher_entries("${game}" "${root}/tools" entries)
    collect_character_api_games("${entries}" "${game}" "Generated" actual)
    if(NOT "${actual}" STREQUAL "${expected}")
        message(FATAL_ERROR "Expected API candidates '${expected}', got '${actual}'")
    endif()
endfunction()

check_selection("Existing\n" "Existing")
check_selection(" Existing\r\nAdded\nTrial\nGenerated\nAdded\n" "Added;Existing")
check_selection("Trial\nGenerated\n" "")
check_selection("" "")

# The explicit single-game launcher selection takes precedence over the file.
collect_character_api_games("${game}/Added/Entry.h;${root}/tools/Editor/Entry.h" "${game}" "Generated" actual)
if(NOT actual STREQUAL "Added")
    message(FATAL_ERROR "Explicit launcher selection lost: ${actual}")
endif()
