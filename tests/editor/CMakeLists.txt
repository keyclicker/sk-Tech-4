# Tests of the level editor. Its logic needs no GPU

add_executable( sktech4-editor-tests
	camera_test.cpp
	geometry_test.cpp
	handles_test.cpp
	selection_test.cpp
	../Test.cpp
	../TestMain.cpp
	../TestSystem.cpp
	../../framework/File.cpp
	../../framework/Unzip.cpp
)
target_link_libraries( sktech4-editor-tests PRIVATE editor miniz )
target_compile_definitions( sktech4-editor-tests PRIVATE
	EDIT_TEST_DATA="${PROJECT_SOURCE_DIR}/tests/data" )
if( EMSCRIPTEN )
	target_link_options( sktech4-editor-tests PRIVATE
		-sENVIRONMENT=node
		-sNODERAWFS
		-sALLOW_MEMORY_GROWTH
		-sSTACK_SIZE=1MB
	)
endif()

foreach( group camera geometry handles lines picking selection )
	add_test( NAME editor-${group}
		COMMAND sktech4-editor-tests ${group}. )
endforeach()

# The whole program, used by a robot
find_package( Python3 COMPONENTS Interpreter )
if( TARGET sktech4-editor AND Python3_FOUND AND NOT EMSCRIPTEN )
	add_test( NAME editor-scripts
		COMMAND ${Python3_EXECUTABLE}
			${CMAKE_CURRENT_SOURCE_DIR}/scripts_test.py
			$<TARGET_FILE:sktech4-editor> )

	# drivers of a GPU leave memory behind
	set_tests_properties( editor-scripts PROPERTIES
		SKIP_RETURN_CODE 77
		ENVIRONMENT ASAN_OPTIONS=detect_leaks=0 )
endif()
