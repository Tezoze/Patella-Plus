# The settings of a third-party library that is built with its own CMakeLists: no warnings of its own (build.py fails a
# build on any), none of its warning options, the product's hardening, and nothing it asks of the targets that link it
# except its headers and definitions.

include_guard(GLOBAL)
include("${CMAKE_CURRENT_LIST_DIR}/Hardening.cmake")

function(patella_third_party_library target)
	get_target_property(options ${target} COMPILE_OPTIONS)
	if(options)
		list(FILTER options EXCLUDE REGEX "^[/-](W|we[0-9]|w[0-9]|MP)")
		set_target_properties(${target} PROPERTIES COMPILE_OPTIONS "${options}")
	endif()
	if(MSVC)
		target_compile_options(${target} PRIVATE /W0 /utf-8)
		set_target_properties(${target} PROPERTIES MSVC_DEBUG_INFORMATION_FORMAT ProgramDatabase)
	else()
		target_compile_options(${target} PRIVATE -w)
	endif()
	# A library's PUBLIC cxx_std_17 would put a second standard switch after the project's own (cmake/Warnings.cmake), and
	# Luau's /NATVIS files would go into the client's PDB.
	set_target_properties(${target} PROPERTIES INTERFACE_COMPILE_FEATURES "" INTERFACE_LINK_OPTIONS "")
	patella_target_hardening(${target})
endfunction()
