# Use the launcher's resolved selection, including the StarRelay-only override.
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
    add_custom_target(GenerateCharacterAPI ALL DEPENDS CharacterAPI ${launcher})
    foreach(game IN LISTS games)
        target_sources(CharacterAPI PRIVATE $<TARGET_OBJECTS:${game}Project>)
        set(output "$<TARGET_FILE_DIR:${launcher}>/Game/${game}/Studio/Generated")
        add_custom_command(TARGET GenerateCharacterAPI POST_BUILD
            COMMAND CharacterAPI "${game}" "${output}" --write-if-present
            VERBATIM)
        if(BUILD_TESTING)
            add_test(NAME ${game}APIIndex COMMAND CharacterAPI "${game}"
                "${game_dir}/${game}/Studio/Generated" --check-if-present)
            set_tests_properties(${game}APIIndex PROPERTIES SKIP_RETURN_CODE 77)
        endif()
    endforeach()
endfunction()
