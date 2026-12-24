# sk4, the editing API on the command line. See docs/cli.md.
#
# It has the engine of sktech4-headless in it, without the main() of that one.
# The objects are linked again rather than compiled again.

add_executable( sk4
	CommandLine.cpp
	Help.cpp
	main.cpp
	Output.cpp
	Settings.cpp
	ToolEngine.cpp
	../sys/posix/posix_tool.cpp
)
target_sources( sk4 PRIVATE $<FILTER:
	$<TARGET_OBJECTS:sktech4-headless>,EXCLUDE,entry.cpp> )
target_link_libraries( sk4 PRIVATE edit idlib stb miniz ${CMAKE_DL_LIBS} )

if( SKTECH4_STATIC_GAME )
	target_sources( sk4 PRIVATE $<TARGET_OBJECTS:${SKTECH4_STATIC_GAME}> )
endif()
