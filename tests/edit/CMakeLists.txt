# Tests of the editing API, without the engine and its files

add_executable( sktech4-edit-tests
	history_test.cpp
	json_test.cpp
	operation_test.cpp
	project_test.cpp
	text_test.cpp
	../Test.cpp
	../TestMain.cpp
	../TestSystem.cpp
	../../framework/File.cpp
	../../framework/Unzip.cpp
)
target_link_libraries( sktech4-edit-tests PRIVATE edit miniz )

set( groups history json operation project text )
if( EMSCRIPTEN )
	# in Node, with the files of the machine
	target_link_options( sktech4-edit-tests PRIVATE
		-sENVIRONMENT=node
		-sNODERAWFS
	)
else()
	list( APPEND groups process )
endif()

foreach( group ${groups} )
	add_test( NAME edit-${group} COMMAND sktech4-edit-tests ${group}. )
endforeach()
