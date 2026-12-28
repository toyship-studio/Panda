# Puts the files of a game next to its executable: a step of panda_add_game (PandaGame.cmake).
#
#   cmake -DSDK=<folder> -DSHADERS=<folder> -DUNUSED=<folder>,<folder>… -DDATA=<folder>
#         -DPACKAGES=<folder> -DRESOURCES=<folder> -DLIBRARIES=<folder> -P PandaGameFiles.cmake
#
# RESOURCES is where the game looks for its files, LIBRARIES for its libraries. PACKAGES is the
# folder the language of the scripts has built its packages in, empty where it has none.

# The folder of a game for a phone has a variable of Xcode in its name.
foreach (folder RESOURCES LIBRARIES)
    string(REPLACE "\${EFFECTIVE_PLATFORM_NAME}" "$ENV{EFFECTIVE_PLATFORM_NAME}" ${folder} "${${folder}}")
endforeach ()

# The engine: its resources, the shaders of the platform, its notices. The resources have those of
# every module of the SDK, and the modules the game does not use are taken out.
file(COPY "${SDK}/resources/common/" "${SHADERS}/" "${SDK}/THIRD_PARTY_NOTICES.txt" DESTINATION "${RESOURCES}")
string(REPLACE "," ";" UNUSED "${UNUSED}")
foreach (folder IN LISTS UNUSED)
    file(REMOVE_RECURSE "${RESOURCES}/${folder}")
endforeach ()

# The game: what the editor cooked.
file(REMOVE_RECURSE "${RESOURCES}/.Panda")
file(COPY "${DATA}/" DESTINATION "${RESOURCES}/.Panda")

# The packages of the scripts: their resources, and the libraries that are not in the executable.
set(libraries "")
if (PACKAGES)
    file(GLOB resources "${PACKAGES}/*.bundle" "${PACKAGES}/*.resources")
    file(GLOB libraries "${PACKAGES}/*.framework" "${PACKAGES}/*.dylib" "${PACKAGES}/*.so" "${PACKAGES}/*.dll")
    foreach (library IN LISTS libraries)
        if (library MATCHES "/([^/]+)\\.framework$") # it may be a static library
            file(STRINGS "${library}/${CMAKE_MATCH_1}" archive REGEX "^!<arch>$" LIMIT_COUNT 1 LIMIT_INPUT 65536)
            if (archive)
                list(REMOVE_ITEM libraries "${library}")
            endif ()
        endif ()
    endforeach ()
    if (resources)
        file(COPY ${resources} DESTINATION "${RESOURCES}")
    endif ()
    if (libraries)
        file(COPY ${libraries} DESTINATION "${LIBRARIES}")
    endif ()
endif ()

# Xcode signs the application after this, but not the libraries in it. codesign takes no file with
# extended attributes.
if (NOT CMAKE_HOST_APPLE)
    return()
endif ()
execute_process(COMMAND /usr/bin/xattr -cr "${RESOURCES}")
foreach (library IN LISTS libraries)
    get_filename_component(library "${library}" NAME)
    execute_process(COMMAND /usr/bin/xattr -cr "${LIBRARIES}/${library}")
    if (NOT "$ENV{EXPANDED_CODE_SIGN_IDENTITY}" STREQUAL "")
        execute_process(
            COMMAND /usr/bin/codesign --force --sign "$ENV{EXPANDED_CODE_SIGN_IDENTITY}"
                --preserve-metadata=identifier,entitlements,flags "${LIBRARIES}/${library}"
            OUTPUT_QUIET ERROR_VARIABLE error RESULT_VARIABLE failed)
        if (failed)
            message(FATAL_ERROR "${library} was not signed: ${error}")
        endif ()
    endif ()
endforeach ()
