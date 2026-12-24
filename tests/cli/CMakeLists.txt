# sk4 as a process, on the content of tests/data

add_test( NAME cli
	COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/cli_test.py
		$<TARGET_FILE:sk4> )

add_test( NAME cli-reference
	COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/cli_reference.py
		--check --binary $<TARGET_FILE:sk4> )
