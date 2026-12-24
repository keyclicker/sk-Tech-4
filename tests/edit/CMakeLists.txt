# Tests of the editing API, without the engine and its files

add_executable( sktech4-edit-tests
	json_test.cpp
	../Test.cpp
	../TestMain.cpp
	../TestSystem.cpp
	../../framework/File.cpp
	../../framework/Unzip.cpp
)
target_link_libraries( sktech4-edit-tests PRIVATE edit miniz )

foreach( group json )
	add_test( NAME edit-${group} COMMAND sktech4-edit-tests ${group}. )
endforeach()
