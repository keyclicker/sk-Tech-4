target_sources( engine-sources INTERFACE
	compilers/aas/AASBuild.cpp
	compilers/aas/AASBuild_file.cpp
	compilers/aas/AASBuild_gravity.cpp
	compilers/aas/AASBuild_ledge.cpp
	compilers/aas/AASBuild_merge.cpp
	compilers/aas/AASCluster.cpp
	compilers/aas/AASFile.cpp
	compilers/aas/AASFile_optimize.cpp
	compilers/aas/AASFile_sample.cpp
	compilers/aas/AASFileManager.cpp
	compilers/aas/AASReach.cpp
	compilers/aas/Brush.cpp
	compilers/aas/BrushBSP.cpp
	compilers/dmap/dmap.cpp
	compilers/dmap/facebsp.cpp
	compilers/dmap/glfile.cpp
	compilers/dmap/leakfile.cpp
	compilers/dmap/map.cpp
	compilers/dmap/optimize.cpp
	compilers/dmap/output.cpp
	compilers/dmap/portals.cpp
	compilers/dmap/shadowopt3.cpp
	compilers/dmap/tritjunction.cpp
	compilers/dmap/tritools.cpp
	compilers/dmap/ubrush.cpp
	compilers/dmap/usurface.cpp
	compilers/roqvq/codec.cpp
	compilers/roqvq/NSBitmapImageRep.cpp
	compilers/roqvq/roq.cpp
	compilers/roqvq/roqParam.cpp
)

# draws in an OpenGL window
if( NOT EMSCRIPTEN )
	target_sources( engine-sources INTERFACE compilers/renderbump/renderbump.cpp )
endif()
