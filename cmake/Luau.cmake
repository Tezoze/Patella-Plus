# Luau 0.751: the script machine (Luau.VM) and the compiler from source text (Luau.Compiler). No machine code generator, no
# type checker. Pinned and fetched as cmake/Sdl3.cmake does, and changed in a few places (cmake/LuauPatch.cmake).

include_guard(GLOBAL)
include(FetchContent)
include("${CMAKE_CURRENT_LIST_DIR}/Download.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/ThirdParty.cmake")

# The hash is there for a build folder that has the sources already: a changed command makes CMake run the step again.
set(patella_luau_patch "${CMAKE_CURRENT_LIST_DIR}/LuauPatch.cmake")
file(SHA256 "${patella_luau_patch}" patella_luau_patch_hash)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${patella_luau_patch}")

patella_fetch_declare(patella_luau
	URL https://github.com/luau-lang/luau/archive/refs/tags/0.751.tar.gz
	URL_HASH SHA256=d3646b335c301c2a178ebf4569d4e850941a98ae0a48c53e23d60ce002302112
	PATCH_COMMAND "${CMAKE_COMMAND}" "-DPATCH_HASH=${patella_luau_patch_hash}" -P "${patella_luau_patch}"
	EXCLUDE_FROM_ALL
	SYSTEM)

function(patella_add_luau)
	# Its CMakeLists asks for CMake 3.10's policies, in which option() would drop the values set here.
	set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
	set(LUAU_BUILD_CLI OFF)
	set(LUAU_BUILD_TESTS OFF)
	set(LUAU_BUILD_WEB OFF)
	set(LUAU_BUILD_SHARED OFF)
	set(LUAU_EXTERN_C OFF)
	set(LUAU_WERROR OFF)
	set(LUAU_STATIC_CRT ON)
	set(CMAKE_DISABLE_PRECOMPILE_HEADERS ON)
	FetchContent_MakeAvailable(patella_luau)
endfunction()
patella_add_luau()

foreach(library IN ITEMS Luau.Common Luau.Ast Luau.Bytecode Luau.Compiler Luau.VM)
	patella_third_party_library(${library})
endforeach()
