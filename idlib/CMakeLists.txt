# Containers, math, strings and parsers. Linked into the engine and into
# each game module, which keep their own copies of its state.

add_library( idlib STATIC
	Base64.cpp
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
	bv/Frustum_gcc.cpp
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
	math/Simd_Generic.cpp
	math/Vector.cpp
)

target_link_libraries( idlib PUBLIC sktech4-options )

# the sanitizers can't see into id's own heap
if( SKTECH4_SANITIZE )
	target_compile_definitions( idlib PRIVATE USE_LIBC_MALLOC )
endif()
