# sk4 as a process, on the content of tests/data

foreach( test asset cli decl game map picture )
	add_test( NAME cli-${test}
		COMMAND ${Python3_EXECUTABLE}
			${CMAKE_CURRENT_SOURCE_DIR}/${test}_test.py $<TARGET_FILE:sk4> )
endforeach()

add_test( NAME cli-reference
	COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/cli_reference.py
		--check --binary $<TARGET_FILE:sk4> )
