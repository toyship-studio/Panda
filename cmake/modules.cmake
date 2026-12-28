# Modules are the folders of Modules/ with a module.json (context/plugins.md). This file finds
# them, builds the parts of each and writes the table of all of them, so a new module is a folder in
# Modules/, not an edit of a CMakeLists.txt.
#
#   panda_scan_modules(<out-var> <modules-dir>)
#       fills <out-var> with the folder names of the enabled modules, dependencies first. Every
#       folder with a module.json and a CMakeLists.txt gets option(PANDA_MODULE_<FOLDER> ... ON);
#       PANDA_MODULES (ON) switches all of them off at once, which is what the no-modules job of CI
#       uses. A module switched off while a module that depends on it stays on stops the configure
#       and names the two options to change.
#
#   panda_package([STATIC_TARGET <name>] [EDITOR_STATIC_TARGET <name>])
#       the static libraries of a module: called by the CMakeLists.txt in its folder.
#
#   panda_add_module_table(<target>)
#       the library with builtinModules() (Panda/Packages/BuiltinModules.hpp) and every module: a
#       program that links it has all of them and registers those its project has enabled.

option(PANDA_MODULES "Build the modules found in Modules/ (each has its own PANDA_MODULE_<FOLDER> option as well)" ON)

function(panda_scan_modules OUT_VAR MODULES_DIRECTORY)
    file(GLOB _entries LIST_DIRECTORIES true CONFIGURE_DEPENDS "${MODULES_DIRECTORY}/*")
    list(SORT _entries)
    set(_names "")
    foreach (_entry IN LISTS _entries)
        if (NOT IS_DIRECTORY "${_entry}")
            continue()
        endif ()
        get_filename_component(_name "${_entry}" NAME)
        if (NOT EXISTS "${_entry}/module.json")
            message(STATUS "Modules/${_name}: no module.json, not a module")
            continue()
        endif ()
        if (NOT EXISTS "${_entry}/CMakeLists.txt")
            message(WARNING "Modules/${_name} has a module.json but no CMakeLists.txt; skipped")
            continue()
        endif ()
        # The manifest is an input of the configure: its version, its parts and its dependencies
        # go into the build, so an edit of it configures again by itself.
        set_property(DIRECTORY "${CMAKE_SOURCE_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_entry}/module.json")
        file(READ "${_entry}/module.json" _manifest)
        string(JSON _id ERROR_VARIABLE _error GET "${_manifest}" id)
        if (_error)
            message(FATAL_ERROR "Modules/${_name}/module.json has no id: ${_error}")
        endif ()
        set(_dependencies "")
        string(JSON _count ERROR_VARIABLE _error LENGTH "${_manifest}" dependencies)
        if (NOT _error AND _count GREATER 0)
            math(EXPR _last "${_count} - 1")
            foreach (_index RANGE 0 ${_last})
                string(JSON _dependency GET "${_manifest}" dependencies ${_index} id)
                list(APPEND _dependencies "${_dependency}")
            endforeach ()
        endif ()
        string(TOUPPER "${_name}" _upper)
        string(MAKE_C_IDENTIFIER "${_upper}" _upper)
        option(PANDA_MODULE_${_upper} "Build the ${_name} module (${_id})" ON)
        string(MAKE_C_IDENTIFIER "${_id}" _key)
        list(APPEND _names "${_name}")
        set(_module_${_name}_option "PANDA_MODULE_${_upper}")
        set(_module_${_name}_dependencies "${_dependencies}")
        set(_module_by_id_${_key} "${_name}")
    endforeach ()

    # The enabled set: the master switch and the option of the module.
    set(_enabled "")
    set(_disabled "")
    foreach (_name IN LISTS _names)
        set(_option "${_module_${_name}_option}")
        if (PANDA_MODULES AND ${_option})
            list(APPEND _enabled "${_name}")
        else ()
            list(APPEND _disabled "${_name}")
        endif ()
    endforeach ()

    # Dependencies first. A dependency that is unknown or switched off stops the configure.
    set(_ordered "")
    set(_remaining "${_enabled}")
    while (_remaining)
        set(_progress FALSE)
        foreach (_name IN LISTS _remaining)
            set(_ready TRUE)
            foreach (_dependency IN LISTS _module_${_name}_dependencies)
                string(MAKE_C_IDENTIFIER "${_dependency}" _key)
                set(_dependency_name "${_module_by_id_${_key}}")
                if (NOT _dependency_name)
                    message(FATAL_ERROR "The ${_name} module depends on ${_dependency}, which is not in ${MODULES_DIRECTORY}")
                endif ()
                if (NOT "${_dependency_name}" IN_LIST _enabled)
                    message(FATAL_ERROR "The ${_name} module depends on the ${_dependency_name} module: set ${_module_${_dependency_name}_option}=ON or ${_module_${_name}_option}=OFF")
                endif ()
                if (NOT "${_dependency_name}" IN_LIST _ordered)
                    set(_ready FALSE)
                endif ()
            endforeach ()
            if (_ready)
                list(APPEND _ordered "${_name}")
                list(REMOVE_ITEM _remaining "${_name}")
                set(_progress TRUE)
            endif ()
        endforeach ()
        if (NOT _progress)
            message(FATAL_ERROR "The modules depend on each other in a circle: ${_remaining}")
        endif ()
    endwhile ()

    if (_ordered)
        string(REPLACE ";" ", " _list "${_ordered}")
        message(STATUS "Modules: ${_list}")
    else ()
        message(STATUS "Modules: none")
    endif ()
    if (_disabled)
        string(REPLACE ";" ", " _list "${_disabled}")
        message(STATUS "Modules switched off: ${_list}")
    endif ()
    set(${OUT_VAR} "${_ordered}" PARENT_SCOPE)
endfunction()

# A part of a module is a folder named after it (engine/, editor/, sdk/) with the shape of a library
# inside: include/, src/, resources/.
#  * The engine part (engine/src/Panda/*.cpp, public engine/include/) has the entry point
#    pandaPackageEngine_<id as a C identifier> (Panda/Packages/PackageEntry.hpp). It is in every
#    program of the engine: the editor, the smoke test, a game.
#  * The editor part (editor/src/Panda/*.cpp, editor/include) has the entry point
#    pandaPackageEditor_<id> (PandaEditorKit/EditorPackageEntry.hpp) and is linked into the editor;
#    its editor/resources/* folders get into the bundle of the editor.
#  * The SDK part (sdk/include/Bamboo, the headers of the scripting API of the module; sdk/src,
#    their implementation against the host table) is compiled into the PandaSDK library; the
#    headers ship in the SDK package as include/Bamboo/….
#  * The resources of the engine part (engine/resources/<folder>, named after the module:
#    terrain-shaders) mirror Panda/resources: every folder goes into Resources/<folder> of the
#    programs and into the SDK package. A folder of shaders (*.hlsl) is baked by the common baker
#    (cmake/shader_bake.cmake), and its generated folder takes its place.
#
# What the programs read of it, as global properties: PANDA_MODULE_{TARGETS,SDK_DIRS,INCLUDE_DIRS},
# PANDA_MODULE_EDITOR_TARGETS, the folders PANDA_MODULE_{DATA,SHADER,EDITOR}_RESOURCE_FOLDERS, and
# the C++ of the tables: PANDA_MODULE_{DECLARATIONS,ROWS}, PANDA_MODULE_EDITOR_{DECLARATIONS,ROWS}.
function(panda_package)
    cmake_parse_arguments(arg "" "STATIC_TARGET;EDITOR_STATIC_TARGET" "" ${ARGN})
    set(folder "${CMAKE_CURRENT_SOURCE_DIR}")
    file(READ "${folder}/module.json" manifest) # an input of the configure (panda_scan_modules)
    string(JSON id GET "${manifest}" id)
    string(JSON version GET "${manifest}" version)
    # The name a person reads (the settings of a project list the modules by it); the id when the
    # manifest has none.
    string(JSON name ERROR_VARIABLE error GET "${manifest}" name)
    if (error OR NOT name)
        set(name "${id}")
    endif ()
    string(REGEX REPLACE "[\\\";]" "" name "${name}")
    string(MAKE_C_IDENTIFIER "${id}" c_id)

    set(parts "")
    string(JSON count LENGTH "${manifest}" parts)
    math(EXPR last "${count} - 1")
    foreach (index RANGE ${last})
        string(JSON part GET "${manifest}" parts ${index})
        list(APPEND parts "${part}")
    endforeach ()
    if (NOT "engine" IN_LIST parts)
        message(FATAL_ERROR "panda_package(): ${id} has no engine part in module.json parts")
    endif ()

    # ---- Engine part ----
    set(engine "${arg_STATIC_TARGET}")
    if (NOT engine)
        set(engine ${c_id}_static)
    endif ()
    file(GLOB_RECURSE sources CONFIGURE_DEPENDS "${folder}/engine/src/Panda/*.cpp")
    file(GLOB_RECURSE headers CONFIGURE_DEPENDS "${folder}/engine/src/Panda/*.hpp" "${folder}/engine/include/Panda/*.hpp")
    add_library(${engine} STATIC ${sources} ${headers})
    target_include_directories(${engine} PRIVATE "${folder}/engine/src" PUBLIC "${folder}/engine/include")
    target_compile_definitions(${engine} PRIVATE
        PANDA_PACKAGE_STATIC_ID=pandaPackageEngine_${c_id}
        PANDA_PACKAGE_ID="${id}"
        PANDA_PACKAGE_VERSION="${version}"
    )
    target_compile_features(${engine} PRIVATE cxx_std_20)
    target_link_libraries(${engine} PUBLIC Panda)
    set_property(GLOBAL APPEND PROPERTY PANDA_MODULE_TARGETS ${engine})
    set_property(GLOBAL APPEND PROPERTY PANDA_MODULE_INCLUDE_DIRS "${folder}/engine/include")
    if ("sdk" IN_LIST parts)
        set_property(GLOBAL APPEND PROPERTY PANDA_MODULE_SDK_DIRS "${folder}/sdk")
    endif ()

    # Its resources: a folder of shaders is represented by its generated folder, any other by itself.
    set(resources "")
    file(GLOB resource_folders LIST_DIRECTORIES true CONFIGURE_DEPENDS "${folder}/engine/resources/*")
    foreach (resource_folder IN LISTS resource_folders)
        if (NOT IS_DIRECTORY "${resource_folder}")
            continue()
        endif ()
        get_filename_component(resource_name "${resource_folder}" NAME)
        list(APPEND resources "${resource_name}")
        file(GLOB_RECURSE shaders CONFIGURE_DEPENDS "${resource_folder}/*.hlsl")
        if (shaders)
            set_property(GLOBAL APPEND PROPERTY PANDA_MODULE_SHADER_RESOURCE_FOLDERS "${PANDA_SHADER_GENERATED_ROOT}/${resource_name}")
        else ()
            set_property(GLOBAL APPEND PROPERTY PANDA_MODULE_DATA_RESOURCE_FOLDERS "${resource_folder}")
        endif ()
    endforeach ()

    # Its row of the table.
    set(dependencies "")
    string(JSON count ERROR_VARIABLE error LENGTH "${manifest}" dependencies)
    if (NOT error AND count GREATER 0)
        math(EXPR last "${count} - 1")
        foreach (index RANGE ${last})
            string(JSON dependency GET "${manifest}" dependencies ${index} id)
            list(APPEND dependencies "${dependency}")
        endforeach ()
    endif ()
    foreach (words dependencies resources)
        list(TRANSFORM ${words} REPLACE "^(.+)$" "\"\\1\"")
        list(JOIN ${words} ", " ${words})
    endforeach ()
    set_property(GLOBAL APPEND_STRING PROPERTY PANDA_MODULE_DECLARATIONS "void pandaPackageEngine_${c_id}(Panda::Extensions &);\n")
    set_property(GLOBAL APPEND_STRING PROPERTY PANDA_MODULE_ROWS
        "        {\"${id}\", \"${name}\", \"${version}\", pandaPackageEngine_${c_id}, {${dependencies}}, {${resources}}},\n")

    # ---- Editor part: only where the editor is built ----
    if (NOT "editor" IN_LIST parts OR NOT TARGET PandaEditorKit)
        return()
    endif ()
    set(editor "${arg_EDITOR_STATIC_TARGET}")
    if (NOT editor)
        set(editor ${c_id}_editor_static)
    endif ()
    file(GLOB_RECURSE sources CONFIGURE_DEPENDS "${folder}/editor/src/Panda/*.cpp")
    file(GLOB_RECURSE headers CONFIGURE_DEPENDS "${folder}/editor/src/Panda/*.hpp" "${folder}/editor/include/Panda/*.hpp")
    add_library(${editor} STATIC ${sources} ${headers})
    target_include_directories(${editor} PRIVATE "${folder}/editor/src" PUBLIC "${folder}/editor/include")
    target_compile_definitions(${editor} PRIVATE
        PANDA_PACKAGE_EDITOR_STATIC_ID=pandaPackageEditor_${c_id}
        PANDA_PACKAGE_ID="${id}"
        PANDA_PACKAGE_VERSION="${version}"
    )
    target_compile_features(${editor} PRIVATE cxx_std_20)
    target_link_libraries(${editor} PUBLIC PandaEditorKit ${engine})
    set_property(GLOBAL APPEND PROPERTY PANDA_MODULE_EDITOR_TARGETS ${editor})
    set_property(GLOBAL APPEND_STRING PROPERTY PANDA_MODULE_EDITOR_DECLARATIONS "void pandaPackageEditor_${c_id}(Editor::EditorExtensions &);\n")
    set_property(GLOBAL APPEND_STRING PROPERTY PANDA_MODULE_EDITOR_ROWS "        {\"${id}\", pandaPackageEditor_${c_id}},\n")
    file(GLOB resource_folders LIST_DIRECTORIES true CONFIGURE_DEPENDS "${folder}/editor/resources/*")
    foreach (resource_folder IN LISTS resource_folders)
        if (IS_DIRECTORY "${resource_folder}")
            set_property(GLOBAL APPEND PROPERTY PANDA_MODULE_EDITOR_RESOURCE_FOLDERS "${resource_folder}")
        endif ()
    endforeach ()
endfunction()

function(panda_add_module_table target)
    get_property(declarations GLOBAL PROPERTY PANDA_MODULE_DECLARATIONS)
    get_property(rows GLOBAL PROPERTY PANDA_MODULE_ROWS)
    get_property(modules GLOBAL PROPERTY PANDA_MODULE_TARGETS)
    set(source "${CMAKE_CURRENT_BINARY_DIR}/${target}.cpp")
    file(CONFIGURE OUTPUT "${source}" CONTENT
"// Written by cmake/modules.cmake: the modules of this build, dependencies first.
#include <Panda/Packages/BuiltinModules.hpp>

${declarations}
namespace Panda {

const std::vector<BuiltinModule> &builtinModules() {
    static const std::vector<BuiltinModule> modules = {
${rows}    };
    return modules;
}

} // namespace Panda
" @ONLY)
    add_library(${target} STATIC "${source}")
    target_link_libraries(${target} PUBLIC Panda ${modules})
endfunction()
