# patella_edit(<file> <count> <old> <new>): changes a file of an unpacked library (cmake/LuauPatch.cmake, cmake/RmlUiPatch.cmake).
# The old text must be there exactly <count> times; a file that has the new text already is left as it is.

include_guard(GLOBAL)

function(patella_edit file count old new)
	file(READ "${file}" text)
	string(FIND "${text}" "${new}" done)
	if(NOT done EQUAL -1)
		return()
	endif()
	string(REPLACE "${old}" "" without "${text}")
	string(LENGTH "${text}" before)
	string(LENGTH "${without}" after)
	string(LENGTH "${old}" length)
	math(EXPR expected "${count} * ${length}")
	math(EXPR removed "${before} - ${after}")
	if(NOT removed EQUAL expected)
		message(FATAL_ERROR "${CMAKE_SCRIPT_MODE_FILE}: ${file} doesn't have this ${count} times:\n${old}")
	endif()
	string(REPLACE "${old}" "${new}" text "${text}")
	file(WRITE "${file}" "${text}")
endfunction()
