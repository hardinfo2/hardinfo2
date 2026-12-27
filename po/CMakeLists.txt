include(Translations)
add_translations_directory("hardinfo2")
add_custom_target(pot
    COMMAND ./updatepo.sh --pot-only
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
    COMMENT "Building translation catalog")
