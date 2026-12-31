# The client's own modules (modules/) and skins (skins/), built into the executable: tools/embed_modules.py writes their files as
# src/mods/OwnModules.h's OwnFiles() and OwnSkins() into the build folder. Used by cmake/WindowsX64.cmake and cmake/LinuxX64.cmake:
#
#	include(cmake/OwnModules.cmake)
#	patella_embed_modules(<output.cpp>)
#	patella_embed_skins(<output.cpp>)
#
# Needs Python3_EXECUTABLE (find_package(Python3 ... Interpreter)). The script, the folder and each file in it are
# configure dependencies, so a new, changed or deleted file configures again.

include_guard(GLOBAL)

function(patella_embed_modules output)
	patella_embed_folder(modules "${output}")
endfunction()

function(patella_embed_skins output)
	patella_embed_folder(skins "${output}" --skins)
endfunction()

function(patella_embed_folder folder output)
	file(GLOB_RECURSE module_files CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/${folder}/*")
	set_property(DIRECTORY "${PROJECT_SOURCE_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
		"${PROJECT_SOURCE_DIR}/tools/embed_modules.py" "${PROJECT_SOURCE_DIR}/${folder}" ${module_files})
	execute_process(
		COMMAND "${Python3_EXECUTABLE}" -I "${PROJECT_SOURCE_DIR}/tools/embed_modules.py" ${ARGN} "${PROJECT_SOURCE_DIR}/${folder}" "${output}"
		RESULT_VARIABLE embed_result ERROR_VARIABLE embed_error)
	if(NOT embed_result EQUAL 0)
		message(FATAL_ERROR "tools/embed_modules.py failed (${embed_result}):\n${embed_error}")
	endif()
endfunction()
