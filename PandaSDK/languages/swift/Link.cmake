# Makes what a program is linked with of what SwiftPM has built: the library of the scripts, and a
# file of arguments for the linker, which names what the packages the scripts use come with. A step
# of language.cmake after every build of the package: only then the folder of its products says what
# that is. The library is written when anything has changed, and the program is linked again.
#
#   cmake -DPRODUCTS=<folder of SwiftPM> -DLIBRARY=<the library> -DARGUMENTS=<the file> -DSYSTEM=<CMAKE_SYSTEM_NAME>
#         -DCONFIGURATION=<name> -DLIBRARIES=<where the program finds libraries> -DAR=<ar> -P Link.cmake

if (SYSTEM MATCHES "^(Darwin|iOS)$")
    set(apple TRUE)
endif ()
set(built "${PRODUCTS}/libscripts.a") # so it is named on every platform
file(GLOB static "${PRODUCTS}/*.a" "${PRODUCTS}/*.lib")
list(REMOVE_ITEM static "${built}")
file(GLOB dynamic "${PRODUCTS}/*.dylib" "${PRODUCTS}/*.so")
file(GLOB frameworks "${PRODUCTS}/*.framework")

set(arguments "")
function(argument)
    foreach (word IN LISTS ARGN)
        string(APPEND arguments "\"${word}\"\n")
    endforeach ()
    set(arguments "${arguments}" PARENT_SCOPE)
endfunction()

# The scripts are taken whole: a program finds a conformance of Swift or a category of Objective-C as
# it runs, and the linker leaves the object of one that nothing names in the library. So is a static
# library of a package that has any — a framework may be one too.
set(whole "${LIBRARY}")
set(binaries ${static})
foreach (framework IN LISTS frameworks)
    get_filename_component(name "${framework}" NAME_WE)
    list(APPEND binaries "${framework}/${name}")
    argument("-F${PRODUCTS}" -framework "${name}")
endforeach ()
foreach (binary IN LISTS binaries)
    file(STRINGS "${binary}" archive REGEX "^!<arch>$" LIMIT_COUNT 1 LIMIT_INPUT 65536)
    file(STRINGS "${binary}" found REGEX "^__(objc_catlist|swift5_proto)$" LIMIT_COUNT 1)
    if (archive AND found)
        list(APPEND whole "${binary}")
    endif ()
endforeach ()
argument(${static})
foreach (library IN LISTS dynamic)
    if (apple)
        argument("${library}")
    else ()
        get_filename_component(name "${library}" NAME)
        argument("-L${PRODUCTS}" "-l:${name}") # by its path the program would look for it there alone
    endif ()
endforeach ()
foreach (library IN LISTS whole)
    if (apple)
        argument(-Xlinker -force_load -Xlinker "${library}")
    elseif (SYSTEM STREQUAL "Windows")
        argument("/WHOLEARCHIVE:${library}")
    else ()
        argument(-Xlinker --whole-archive "${library}" -Xlinker --no-whole-archive)
    endif ()
endforeach ()
if (dynamic OR frameworks)
    argument(-Xlinker -rpath -Xlinker "${LIBRARIES}")
endif ()

# A debugger learns the types of the scripts from their modules, where the linker is told of them.
if (apple AND CONFIGURATION STREQUAL "Debug")
    file(GLOB modules "${PRODUCTS}/Modules/*.swiftmodule" "${PRODUCTS}/*.swiftmodule/*.swiftmodule")
    foreach (module IN LISTS modules)
        argument(-Xlinker -add_ast_path -Xlinker "${module}")
    endforeach ()
endif ()

set(changed TRUE)
if (EXISTS "${LIBRARY}" AND EXISTS "${ARGUMENTS}")
    file(READ "${ARGUMENTS}" former)
    if (former STREQUAL arguments)
        set(changed FALSE)
    endif ()
endif ()
foreach (file IN LISTS built static frameworks)
    if ("${file}" IS_NEWER_THAN "${LIBRARY}")
        set(changed TRUE)
    endif ()
endforeach ()
if (NOT changed)
    return()
endif ()
file(WRITE "${ARGUMENTS}" "${arguments}")

# The library of swiftbuild holds the static libraries of the packages too, some objects twice. The
# object of every target lies next to it: the library is made of those.
set(objects "")
if (apple)
    execute_process(COMMAND "${AR}" t "${built}" OUTPUT_VARIABLE members COMMAND_ERROR_IS_FATAL ANY)
    string(REGEX MATCHALL "[^\n]+\\.o" members "${members}")
    list(REMOVE_DUPLICATES members)
    foreach (member IN LISTS members)
        if (EXISTS "${PRODUCTS}/${member}")
            list(APPEND objects "${PRODUCTS}/${member}")
        endif ()
    endforeach ()
endif ()
file(REMOVE "${LIBRARY}")
if (objects)
    execute_process(COMMAND "${AR}" rcs "${LIBRARY}" ${objects} COMMAND_ERROR_IS_FATAL ANY)
else ()
    file(COPY_FILE "${built}" "${LIBRARY}")
endif ()
