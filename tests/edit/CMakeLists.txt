# Tests of the editing API, without the engine and its files

add_executable( sktech4-edit-tests
	assets_test.cpp
	compile_test.cpp
	decl_test.cpp
	diff_test.cpp
	documents_test.cpp
	geometry_test.cpp
	history_test.cpp
	json_test.cpp
	map_test.cpp
	media_test.cpp
	MapCompare.cpp
	operation_test.cpp
	project_test.cpp
	query_test.cpp
	text_test.cpp
	../Test.cpp
	../TestMain.cpp
	../TestSystem.cpp
	../../framework/File.cpp
	../../framework/Unzip.cpp
)
target_link_libraries( sktech4-edit-tests PRIVATE edit miniz )
target_compile_definitions( sktech4-edit-tests PRIVATE
	EDIT_TEST_DATA="${PROJECT_SOURCE_DIR}/tests/data" )

set( groups assets compile decl diff documents geometry history json map media
	operation project query text )
if( EMSCRIPTEN )
	# in Node, with the files of the machine
	target_link_options( sktech4-edit-tests PRIVATE
		-sENVIRONMENT=node
		-sNODERAWFS
		-sALLOW_MEMORY_GROWTH
		-sSTACK_SIZE=1MB
	)
else()
	list( APPEND groups process )
endif()

foreach( group ${groups} )
	add_test( NAME edit-${group} COMMAND sktech4-edit-tests ${group}. )
endforeach()

# the maps of the demo, which is not ours to put into the repository
add_test( NAME edit-demo COMMAND sktech4-edit-tests demo. )
set_tests_properties( edit-demo PROPERTIES
	SKIP_REGULAR_EXPRESSION "SKTECH4_DATA is not set" )
