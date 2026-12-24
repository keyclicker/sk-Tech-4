# Containers, math, strings and parsers. Linked into the engine and into
# each game module, which keep their own copies of its state.

add_library( idlib STATIC
	BitMsg.cpp
	CmdArgs.cpp
	Dict.cpp
	Heap.cpp
	LangDict.cpp
	Lexer.cpp
	Lib.cpp
	MapFile.cpp
	Parser.cpp
	precompiled.cpp
	Str.cpp
	Timer.cpp
	Token.cpp
	bv/Bounds.cpp
	bv/Box.cpp
	bv/Frustum.cpp
	bv/Sphere.cpp
	containers/HashIndex.cpp
	geometry/DrawVert.cpp
	geometry/JointTransform.cpp
	geometry/Surface.cpp
	geometry/Surface_Patch.cpp
	geometry/Surface_Polytope.cpp
	geometry/Surface_SweptSpline.cpp
	geometry/TraceModel.cpp
	geometry/Winding.cpp
	geometry/Winding2D.cpp
	hashing/CRC32.cpp
	hashing/MD4.cpp
	hashing/MD5.cpp
	math/Angles.cpp
	math/Complex.cpp
	math/Lcp.cpp
	math/Math.cpp
	math/Matrix.cpp
	math/Ode.cpp
	math/Plane.cpp
	math/Pluecker.cpp
	math/Polynomial.cpp
	math/Quat.cpp
	math/Rotation.cpp
	math/Simd.cpp
	math/Trig.cpp
	math/Vector.cpp
)

target_link_libraries( idlib PUBLIC sktech4-options )
set_target_properties( idlib PROPERTIES SKTECH4_ALL_WARNINGS ON )

# GCC leaves loops of unknown length alone below -O3, and what it makes of
# straight code (SLP) is slower than before. Every browser with WebGPU has the
# vector instructions
set( simdOptions $<$<NOT:$<CONFIG:Debug>>:-O3> )
if( CMAKE_CXX_COMPILER_ID STREQUAL "GNU" )
	list( APPEND simdOptions -fno-tree-slp-vectorize )
endif()
if( EMSCRIPTEN )
	list( APPEND simdOptions -msimd128 )
endif()
set_source_files_properties( math/Simd.cpp PROPERTIES
	COMPILE_OPTIONS "${simdOptions}" )
