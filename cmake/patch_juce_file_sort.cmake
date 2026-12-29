function(patch_juce_file_sort juce_dir)
    find_package(Git QUIET)
    if(NOT GIT_EXECUTABLE)
        message(FATAL_ERROR "Git is required to patch the JUCE file browser")
    endif()

    set(patch_file "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/../patches/juce-recent-files-first.patch")
    execute_process(COMMAND "${GIT_EXECUTABLE}" apply --reverse --check "${patch_file}"
                    WORKING_DIRECTORY "${juce_dir}"
                    RESULT_VARIABLE already_applied
                    OUTPUT_QUIET ERROR_QUIET)
    if(already_applied EQUAL 0)
        return()
    endif()

    execute_process(COMMAND "${GIT_EXECUTABLE}" apply "${patch_file}"
                    WORKING_DIRECTORY "${juce_dir}"
                    RESULT_VARIABLE result)
    if(NOT result EQUAL 0)
        message(FATAL_ERROR "Failed to apply JUCE recent-files patch")
    endif()
endfunction()

function(patch_juce_file_sort_android juce_dir out_contents out_unity)
    set(src "${juce_dir}/modules/juce_gui_basics/filebrowser/juce_DirectoryContentsList.cpp")
    set(unity "${juce_dir}/modules/juce_gui_basics/juce_gui_basics_5.cpp")
    file(READ "${src}" content)
    string(REPLACE "\r\n" "\n" content "${content}")
    set(old "        std::sort (files.begin(), files.end(), [] (const FileInfo* a, const FileInfo* b)\n        {\n           #if JUCE_WINDOWS\n            if (a->isDirectory != b->isDirectory)\n                return a->isDirectory;\n           #endif\n\n            return a->filename.compareNatural (b->filename) < 0;\n        });")
    set(new "        std::sort (files.begin(), files.end(), [] (const FileInfo* a, const FileInfo* b)\n        {\n            if (a->isDirectory != b->isDirectory)\n                return a->isDirectory;\n\n            if (! a->isDirectory && a->modificationTime != b->modificationTime)\n                return a->modificationTime > b->modificationTime;\n\n            return a->filename.compareNatural (b->filename) < 0;\n        });")
    string(FIND "${content}" "${old}" pos)
    if(pos EQUAL -1)
        message(FATAL_ERROR "JUCE file browser sort block not found")
    endif()
    string(REPLACE "${old}" "${new}" content "${content}")
    get_filename_component(out_dir "${out_contents}" DIRECTORY)
    file(MAKE_DIRECTORY "${out_dir}")
    file(WRITE "${out_contents}" "${content}")

    file(READ "${unity}" unity_content)
    string(REPLACE "\r\n" "\n" unity_content "${unity_content}")
    string(REPLACE "#include \"filebrowser/juce_DirectoryContentsList.cpp\""
                   "#include \"${out_contents}\"" unity_content "${unity_content}")
    file(WRITE "${out_unity}" "${unity_content}")
endfunction()
