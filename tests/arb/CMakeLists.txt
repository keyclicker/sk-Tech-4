# Tests of renderer/arb.
#
# arb-unit always runs. The others are skipped unless these are set in the
# environment of ctest:
#
#	ARB_TEST_CHROMIUM	a Chromium with WebGPU, to compile and run the WGSL.
#						Needs Node and the playwright-core package, found
#						through NODE_PATH if it is not installed here.
#	ARB_TEST_SOFTWARE	set to 1 to use SwiftShader, which comes with
#						Chromium, on machines without a GPU.
#	ARB_TEST_GLPROGS	a directory with ARB programs of a game. Never
#						commit those, or what they translate to.

set( SKIPPED 77 )

add_executable( arb-unit unit_test.cpp )
target_link_libraries( arb-unit PRIVATE arb-wgsl )
add_test( NAME arb-unit COMMAND arb-unit )

add_executable( arb2wgsl arb2wgsl.cpp )
target_link_libraries( arb2wgsl PRIVATE arb-wgsl )

add_executable( arb-glprogs glprogs_test.cpp )
target_link_libraries( arb-glprogs PRIVATE arb-wgsl )
add_test( NAME arb-glprogs COMMAND arb-glprogs )
set_tests_properties( arb-glprogs PROPERTIES SKIP_RETURN_CODE ${SKIPPED} )

find_program( NODE_EXECUTABLE node )

if( NODE_EXECUTABLE )
	add_test( NAME arb-webgpu
		COMMAND ${NODE_EXECUTABLE}
			${CMAKE_CURRENT_SOURCE_DIR}/webgpu_test.mjs $<TARGET_FILE:arb2wgsl>
	)
	set_tests_properties( arb-webgpu PROPERTIES
		SKIP_RETURN_CODE ${SKIPPED}
		TIMEOUT 300
	)
endif()
