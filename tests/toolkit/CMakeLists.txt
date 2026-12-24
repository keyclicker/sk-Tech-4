# Tests of the user interface toolkit. idlib is here for the tests, the
# toolkit does without

add_executable( sktech4-toolkit-tests
	kit_test.cpp
	layout_test.cpp
	text_test.cpp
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

foreach( group edit focus input layout text theme tree utf8 )
	add_test( NAME toolkit-${group}
		COMMAND sktech4-toolkit-tests ${group}. )
endforeach()
