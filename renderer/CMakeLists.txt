add_subdirectory( arb )
add_subdirectory( null )

# browsers have no OpenGL of this kind
if( NOT EMSCRIPTEN )
	add_subdirectory( gl )
endif()

if( SKTECH4_WEBGPU )
	add_subdirectory( webgpu )
endif()

target_sources( engine-sources INTERFACE
	Cinematic.cpp
	GuiModel.cpp
	Image_files.cpp
	Image_init.cpp
	Image_load.cpp
	Image_process.cpp
	Image_program.cpp
	Interaction.cpp
	Material.cpp
	Model.cpp
	Model_ase.cpp
	Model_beam.cpp
	Model_liquid.cpp
	Model_lwo.cpp
	Model_ma.cpp
	Model_md3.cpp
	Model_md5.cpp
	Model_prt.cpp
	Model_sprite.cpp
	ModelDecal.cpp
	ModelManager.cpp
	ModelOverlay.cpp
	Program.cpp
	RenderEntity.cpp
	RenderSystem.cpp
	RenderSystem_init.cpp
	RenderWorld.cpp
	RenderWorld_demo.cpp
	RenderWorld_load.cpp
	RenderWorld_portals.cpp
	tr_backend_common.cpp
	tr_debug.cpp
	tr_deform.cpp
	tr_font.cpp
	tr_guisurf.cpp
	tr_light.cpp
	tr_lightrun.cpp
	tr_main.cpp
	tr_orderIndexes.cpp
	tr_polytope.cpp
	tr_shadowbounds.cpp
	tr_stencilshadow.cpp
	tr_subview.cpp
	tr_trace.cpp
	tr_trisurf.cpp
	tr_turboshadow.cpp
	VertexCache.cpp
)
