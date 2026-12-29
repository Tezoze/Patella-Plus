# miniz 3.1.2: zlib compression and CRC-32 for the automap files (patella_miniz). Pinned and fetched as cmake/Sdl3.cmake does.

include_guard(GLOBAL)
include(FetchContent)
include("${CMAKE_CURRENT_LIST_DIR}/Download.cmake")
include("${CMAKE_CURRENT_LIST_DIR}/ThirdParty.cmake")

patella_fetch_declare(patella_miniz
	URL https://github.com/richgel999/miniz/releases/download/3.1.2/miniz-3.1.2.zip
	URL_HASH SHA256=f0446d863f9c19926ad9483c523fdc42e42b8d4a6a431d27e09d49c79a140d9a
	EXCLUDE_FROM_ALL
	SYSTEM)
FetchContent_MakeAvailable(patella_miniz)

add_library(patella_miniz STATIC EXCLUDE_FROM_ALL "${patella_miniz_SOURCE_DIR}/miniz.c")
target_include_directories(patella_miniz SYSTEM PUBLIC "${patella_miniz_SOURCE_DIR}")
target_compile_definitions(patella_miniz PUBLIC MINIZ_NO_STDIO MINIZ_NO_TIME MINIZ_NO_ARCHIVE_APIS)
set_target_properties(patella_miniz PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
patella_third_party_library(patella_miniz)
