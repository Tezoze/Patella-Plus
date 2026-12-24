# RmlUi, the pages of the mods' windows (RmlUi::Core): a commit of 6.4-dev, because 6.3 crashes on some pages. No font engine
# (the client has its own fonts), no Lua plugin, no samples. Pinned and fetched as cmake/Sdl3.cmake does, and changed in a few
# places (cmake/RmlUiPatch.cmake).

include_guard(GLOBAL)
include(FetchContent)
include("${CMAKE_CURRENT_LIST_DIR}/Download.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/ThirdParty.cmake")

# The hash is there for a build folder that has the sources already: a changed command makes CMake run the step again.
set(patella_rmlui_patch "${CMAKE_CURRENT_LIST_DIR}/RmlUiPatch.cmake")
file(SHA256 "${patella_rmlui_patch}" patella_rmlui_patch_hash)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${patella_rmlui_patch}")

patella_fetch_declare(patella_rmlui
	URL https://github.com/mikke89/RmlUi/archive/c77e89e5b3e82f9eba7586b53787645da3493916.tar.gz
	URL_HASH SHA256=0fc25dad3053344c68c83a7942b8620efa68f294d302af489cddafba62fc84f2
	PATCH_COMMAND "${CMAKE_COMMAND}" "-DPATCH_HASH=${patella_rmlui_patch_hash}" -P "${patella_rmlui_patch}"
	EXCLUDE_FROM_ALL
	SYSTEM)

function(patella_add_rmlui)
	# Its CMakeLists asks for CMake 3.10's policies, in which option() would drop the values set here.
	set(CMAKE_POLICY_DEFAULT_CMP0077 NEW)
	set(BUILD_SHARED_LIBS OFF)
	set(RMLUI_FONT_ENGINE none)
	set(RMLUI_SAMPLES OFF)
	set(RMLUI_LUA_BINDINGS OFF)
	set(RMLUI_PRECOMPILED_HEADERS OFF)
	set(RMLUI_COMPILER_OPTIONS OFF)
	set(RMLUI_INSTALL_RUNTIME_DEPENDENCIES OFF)
	set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
	set(CMAKE_DISABLE_PRECOMPILE_HEADERS ON)
	# Not next to the client, where its own script would put it.
	set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}/_deps/patella_rmlui-lib")
	FetchContent_MakeAvailable(patella_rmlui)
endfunction()
patella_add_rmlui()

patella_third_party_library(rmlui_core)
