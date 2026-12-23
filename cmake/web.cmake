# The web target: Emscripten, wasm32, one thread. Included first of all, as
# every object and every link needs the same exceptions.

# common->Error is a C++ exception
add_compile_options( -fwasm-exceptions )
add_link_options( -fwasm-exceptions )

# sktech4_web_executable( <target> )
#
# Turn an executable into an ES module that exports a function to start it,
# for a page or for Node.
function( sktech4_web_executable target )
	set_target_properties( ${target} PROPERTIES SUFFIX .mjs )

	# main returns to the browser and the engine runs on from callbacks,
	# until exit() ends it.
	# The heap starts with what the menu needs, a map doubles it
	target_link_options( ${target} PRIVATE
		-sMODULARIZE
		-sEXPORT_ES6
		-sEXPORT_NAME=createEngine
		-sEXPORTED_RUNTIME_METHODS=FS,HEAPU8,NODEFS
		-sFORCE_FILESYSTEM
		-lnodefs.js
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
