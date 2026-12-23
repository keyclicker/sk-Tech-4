# The web target: Emscripten, wasm32, one thread. Included first of all, as
# every object and every link needs the same exceptions.

# common->Error is a C++ exception
add_compile_options( -fwasm-exceptions )
add_link_options( -fwasm-exceptions )

# sktech4_web_engine( <target> )
#
# What every executable with the engine in it needs.
function( sktech4_web_engine target )
	# main returns to the browser and the engine runs on from callbacks,
	# until exit() ends it.
	# The heap starts with what the menu needs, a map doubles it
	target_link_options( ${target} PRIVATE
		-sEXIT_RUNTIME

		-sALLOW_MEMORY_GROWTH
		-sINITIAL_MEMORY=256MB
		-sMAXIMUM_MEMORY=2GB
		-sSTACK_SIZE=4MB
	)

	# traps say what was wrong instead of `unreachable`
	target_link_options( ${target} PRIVATE
		$<$<CONFIG:Debug>:-sASSERTIONS=2>
		$<$<CONFIG:Debug>:-sSTACK_OVERFLOW_CHECK=2>
		$<$<CONFIG:Debug>:-sSAFE_HEAP=1>
	)
endfunction()

# sktech4_web_executable( <target> <filesystem> )
#
# Turn an executable into an ES module that exports a function to start it.
# The filesystem keeps files between runs: IDBFS for a page, NODEFS for Node.
function( sktech4_web_executable target filesystem )
	string( TOLOWER ${filesystem} filesystem_library )

	set_target_properties( ${target} PROPERTIES SUFFIX .mjs )

	sktech4_web_engine( ${target} )
	target_link_options( ${target} PRIVATE
		-sMODULARIZE
		-sEXPORT_ES6
		-sEXPORT_NAME=createEngine
		-sEXPORTED_RUNTIME_METHODS=FS,HEAPU8,callMain,${filesystem}
		-sFORCE_FILESYSTEM
		-l${filesystem_library}.js
	)
endfunction()

# sktech4_web_page( <target> )
#
# Put an executable and the page that runs it into www/ of the build folder,
# ready to be served.
function( sktech4_web_page target )
	set( page ${PROJECT_SOURCE_DIR}/web/page )
	set( www ${CMAKE_BINARY_DIR}/www )

	sktech4_web_executable( ${target} IDBFS )
	target_link_options( ${target} PRIVATE -sENVIRONMENT=web )
	set_target_properties( ${target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${www} )

	file( GLOB files CONFIGURE_DEPENDS ${page}/* )
	add_custom_command( OUTPUT ${CMAKE_BINARY_DIR}/page.stamp
		COMMAND ${CMAKE_COMMAND} -E copy_if_different ${files} ${www}
		COMMAND ${CMAKE_COMMAND} -E touch ${CMAKE_BINARY_DIR}/page.stamp
		DEPENDS ${files}
	)
	add_custom_target( ${target}-page ALL DEPENDS ${CMAKE_BINARY_DIR}/page.stamp )
	add_dependencies( ${target} ${target}-page )
endfunction()
