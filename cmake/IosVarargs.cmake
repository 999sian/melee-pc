# iOS game objects come from tools/gcc_ios_launcher.py's Linux GCC, which
# passes variadic arguments in registers; Apple's libc and the Clang-compiled
# src/pc read them from the stack (issue #161). The launcher renames the game
# code's variadic calls to GCC-compiled stand-ins, added to the game library
# here, and the linked objects are checked afterwards so a new call cannot
# slip back across the boundary. See src/pc/ios_varargs.c, tools/ios_varargs.py.
function(melee_enable_ios_varargs executable game_library)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    set(_root "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/..")
    target_sources(${game_library} PRIVATE
        "${_root}/src/pc/ios_varargs.c"
        "${_root}/src/pc/libc/pc_vsnprintf.c"
        "${_root}/src/pc/libc/pc_vsscanf.c")
    # The redirect table is compiled into every game object.
    get_target_property(_game_sources ${game_library} SOURCES)
    set_property(SOURCE ${_game_sources} APPEND PROPERTY OBJECT_DEPENDS
        "${_root}/tools/gcc_ios_launcher.py;${_root}/tools/ios_varargs.py")

    set(_lists "${CMAKE_CURRENT_BINARY_DIR}/ios_varargs")
    file(GENERATE OUTPUT "${_lists}/gcc_objects.txt"
        CONTENT "$<JOIN:$<TARGET_OBJECTS:${game_library}>,\n>\n")
    file(GENERATE OUTPUT "${_lists}/clang_objects.txt"
        CONTENT "$<JOIN:$<TARGET_OBJECTS:${executable}>,\n>\n")
    # Every header the game code can include declares the functions checked:
    # the SDK's libc, the port and decomp trees, and the game's include path.
    add_custom_command(TARGET ${executable} POST_BUILD
        COMMAND "${Python3_EXECUTABLE}" "${_root}/tools/ios_varargs.py" check
            --gcc-objects "${_lists}/gcc_objects.txt"
            --clang-objects "${_lists}/clang_objects.txt"
            --scan "${IOS_SDK_PATH}/usr/include" "${_root}/src" "${_root}/extern/aurora/lib"
                "$<TARGET_PROPERTY:${game_library},INCLUDE_DIRECTORIES>"
        COMMAND_EXPAND_LISTS
        VERBATIM
        COMMENT "Checking iOS variadic calls stay on one ABI")
endfunction()
