# The resource pictures (cursors, icon, bitmaps) of the local Tibia.exe, which src/res/Patella.rc
# includes: extracted at configure time by tools/extract_resources.py. Used by cmake/WindowsX64.cmake and
# cmake/LinuxX64.cmake:
#
#	include(cmake/Resources.cmake)
#	patella_resource_pictures()
#
# sets PATELLA_RES_DIR, the folder with the pictures, and PATELLA_HAS_PLACEHOLDERS. Tibia.exe and the script are configure
# dependencies, so a new Tibia.exe configures again. Needs Python3_EXECUTABLE (find_package(Python3 ... Interpreter)).
#
# The icon is always the client's own, packaging/patella.ico (drawn from patella.svg beside it), in either folder.
#
# The placeholders (tools/placeholder_resources.py): neutral pictures under the same file names, generated from nothing
# but the script, in a folder of their own (res-placeholder). They are used
# - where there is no Tibia.exe in the source tree and PATELLA_TIBIA_EXE names no other. Decided at each configure and
#   not kept in the cache: with a Tibia.exe there, the next build has the real pictures.
# - with PATELLA_PLACEHOLDER_RESOURCES=ON (the hosted CI and the packages), which is refused where a Tibia.exe is present, so
#   it can never quietly replace the real pictures in a local build.

include_guard(GLOBAL)

function(patella_extract_resources tibia_exe out_dir)
	set_property(DIRECTORY "${PROJECT_SOURCE_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
		"${tibia_exe}" "${PROJECT_SOURCE_DIR}/tools/extract_resources.py")
	execute_process(
		COMMAND "${Python3_EXECUTABLE}" -I "${PROJECT_SOURCE_DIR}/tools/extract_resources.py"
			"${tibia_exe}" "${out_dir}"
		RESULT_VARIABLE extract_result
		OUTPUT_VARIABLE extract_output
		ERROR_VARIABLE extract_output)
	if(NOT extract_result EQUAL 0)
		message(FATAL_ERROR "tools/extract_resources.py failed (${extract_result}):\n${extract_output}")
	endif()
endfunction()

function(patella_placeholder_resources out_dir)
	set_property(DIRECTORY "${PROJECT_SOURCE_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
		"${PROJECT_SOURCE_DIR}/tools/placeholder_resources.py" "${PROJECT_SOURCE_DIR}/packaging/patella.ico")
	execute_process(
		COMMAND "${Python3_EXECUTABLE}" -I "${PROJECT_SOURCE_DIR}/tools/placeholder_resources.py" "${out_dir}"
		RESULT_VARIABLE placeholder_result
		OUTPUT_VARIABLE placeholder_output
		ERROR_VARIABLE placeholder_output)
	if(NOT placeholder_result EQUAL 0)
		message(FATAL_ERROR "tools/placeholder_resources.py failed (${placeholder_result}):\n${placeholder_output}")
	endif()
endfunction()

macro(patella_resource_pictures)
	set(PATELLA_HAS_PLACEHOLDERS OFF)
	if(PATELLA_PLACEHOLDER_RESOURCES)
		foreach(tibia_exe "${PATELLA_TIBIA_EXE}" "${PROJECT_SOURCE_DIR}/Tibia.exe")
			if(EXISTS "${tibia_exe}")
				message(FATAL_ERROR "PATELLA_PLACEHOLDER_RESOURCES=ON refused: ${tibia_exe} exists. The placeholders are "
					"for machines without Tibia.exe (the hosted CI), and must never replace the real pictures in a local build.")
			endif()
		endforeach()
		set(PATELLA_HAS_PLACEHOLDERS ON)
	elseif(NOT EXISTS "${PATELLA_TIBIA_EXE}")
		if(NOT PATELLA_TIBIA_EXE STREQUAL "${PROJECT_SOURCE_DIR}/Tibia.exe")
			message(FATAL_ERROR "PATELLA_TIBIA_EXE names ${PATELLA_TIBIA_EXE}, which is missing")
		endif()
		message(STATUS "No Tibia.exe in ${PROJECT_SOURCE_DIR}: the client gets placeholder cursors")
		set(PATELLA_HAS_PLACEHOLDERS ON)
	endif()
	if(PATELLA_HAS_PLACEHOLDERS)
		set(PATELLA_RES_DIR "${PROJECT_BINARY_DIR}/res-placeholder")
		patella_placeholder_resources("${PATELLA_RES_DIR}")
	else()
		set(PATELLA_RES_DIR "${PROJECT_BINARY_DIR}/res")
		patella_extract_resources("${PATELLA_TIBIA_EXE}" "${PATELLA_RES_DIR}")
		set_property(DIRECTORY "${PROJECT_SOURCE_DIR}" APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/packaging/patella.ico")
		file(COPY_FILE "${PROJECT_SOURCE_DIR}/packaging/patella.ico" "${PATELLA_RES_DIR}/icon_128.ico")
	endif()
endmacro()
