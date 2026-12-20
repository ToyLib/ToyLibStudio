# Use the launcher's resolved selection, including the single-game override.
function(collect_character_api_games entries game_dir toygen_projects output)
    set(games "")
    foreach(entry IN LISTS entries)
        get_filename_component(folder "${entry}" DIRECTORY)
        get_filename_component(parent "${folder}" DIRECTORY)
        get_filename_component(game "${folder}" NAME)
        if(parent STREQUAL game_dir AND NOT game IN_LIST toygen_projects)
            list(APPEND games "${game}")
        endif()
    endforeach()
    set(${output} "${games}" PARENT_SCOPE)
endfunction()

# Link all candidates before asking their constructors which ones have modules.
function(configure_character_api games launcher game_dir)
    if(launcher)
        add_custom_target(GenerateCharacterAPI ALL DEPENDS CharacterAPI ${launcher})
    else()
        add_custom_target(GenerateCharacterAPI DEPENDS CharacterAPI)
        set(launcher CharacterAPI)
    endif()
    foreach(game IN LISTS games)
        target_sources(CharacterAPI PRIVATE $<TARGET_OBJECTS:${game}Project>)
        if(EXISTS "${game_dir}/${game}/KitGear")
            set(catalog "Game/${game}/KitGear/Generated")
        else()
            set(catalog "Game/${game}/Generated")
            add_custom_command(TARGET GenerateCharacterAPI POST_BUILD
                COMMAND CharacterAPI "${game}" "${game_dir}/${game}/Generated" --write-if-present
                VERBATIM)
        endif()
        set(output "$<TARGET_FILE_DIR:${launcher}>/${catalog}")
        add_custom_command(TARGET GenerateCharacterAPI POST_BUILD
            COMMAND CharacterAPI "${game}" "${output}" --write-if-present
            VERBATIM)
        if(BUILD_TESTING)
            add_test(NAME ${game}APIIndex COMMAND CharacterAPI "${game}"
                "${game_dir}/../${catalog}" --check-if-present)
            set_tests_properties(${game}APIIndex PROPERTIES SKIP_RETURN_CODE 77)
        endif()
    endforeach()
endfunction()
