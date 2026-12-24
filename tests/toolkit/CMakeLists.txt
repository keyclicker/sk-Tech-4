# Tests of the user interface toolkit. idlib is here for the tests, the
# toolkit does without

add_executable( sktech4-toolkit-tests
	kit_test.cpp
	layout_test.cpp
	text_test.cpp
	widget_test.cpp
	../Test.cpp
	../TestMain.cpp
	../TestSystem.cpp
	../../framework/File.cpp
	../../framework/Unzip.cpp
)
target_link_libraries( sktech4-toolkit-tests PRIVATE toolkit idlib miniz )
if( EMSCRIPTEN )
	target_link_options( sktech4-toolkit-tests PRIVATE
		-sENVIRONMENT=node
		-sNODERAWFS
		-sALLOW_MEMORY_GROWTH
		-sSTACK_SIZE=1MB
	)
endif()

foreach( group areas edit focus input layout list menu text theme tree utf8
		widget )
	add_test( NAME toolkit-${group}
		COMMAND sktech4-toolkit-tests ${group}. )
endforeach()

if( TARGET toolkit-webgpu AND NOT EMSCRIPTEN )
	add_executable( sktech4-toolkit-pictures pictures.cpp )
	target_link_libraries( sktech4-toolkit-pictures PRIVATE toolkit-webgpu )

	find_package( Python3 COMPONENTS Interpreter )
	if( Python3_FOUND )
		add_test( NAME toolkit-pictures
			COMMAND ${Python3_EXECUTABLE}
				${CMAKE_CURRENT_SOURCE_DIR}/pictures_test.py
				$<TARGET_FILE:sktech4-toolkit-pictures>
				$<TARGET_FILE:sktech4-toolkit> )

		# drivers of a GPU leave memory behind
		set_tests_properties( toolkit-pictures PROPERTIES
			SKIP_RETURN_CODE 77
			ENVIRONMENT ASAN_OPTIONS=detect_leaks=0 )
	endif()
endif()
