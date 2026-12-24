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

# sktech4_web_module( <target> )
#
# Make an executable an ES module.
function( sktech4_web_module target )
	set_target_properties( ${target} PROPERTIES SUFFIX .mjs )
	target_link_options( ${target} PRIVATE -sMODULARIZE -sEXPORT_ES6 )
endfunction()

# sktech4_web_folder( <target> <page> <www> )
#
# Put an executable and the files of a page into a folder, ready to be served.
function( sktech4_web_folder target page www )
	set_target_properties( ${target} PROPERTIES RUNTIME_OUTPUT_DIRECTORY ${www} )

	set( stamp ${CMAKE_BINARY_DIR}/${target}-page.stamp )
	file( GLOB files CONFIGURE_DEPENDS ${page}/* )
	add_custom_command( OUTPUT ${stamp}
		COMMAND ${CMAKE_COMMAND} -E copy_if_different ${files} ${www}
		COMMAND ${CMAKE_COMMAND} -E touch ${stamp}
		DEPENDS ${files}
	)
	add_custom_target( ${target}-page ALL DEPENDS ${stamp} )
	add_dependencies( ${target} ${target}-page )
endfunction()

# sktech4_web_executable( <target> <filesystem> )
#
# Turn an executable into an ES module that exports a function to start it.
# The filesystem keeps files between runs: IDBFS for a page, NODEFS for Node.
function( sktech4_web_executable target filesystem )
	string( TOLOWER ${filesystem} filesystem_library )

	sktech4_web_module( ${target} )
	sktech4_web_engine( ${target} )
	target_link_options( ${target} PRIVATE
		-sEXPORT_NAME=createEngine
		-sEXPORTED_RUNTIME_METHODS=FS,HEAPU8,callMain,${filesystem}
		-sFORCE_FILESYSTEM
		-l${filesystem_library}.js
	)
endfunction()

# sktech4_web_page( <target> )
#
# The engine and its page, in www/ of the build folder.
function( sktech4_web_page target )
	sktech4_web_executable( ${target} IDBFS )
	target_link_options( ${target} PRIVATE -sENVIRONMENT=web )
	sktech4_web_folder( ${target}
		${PROJECT_SOURCE_DIR}/web/page
		${CMAKE_BINARY_DIR}/www )
endfunction()
