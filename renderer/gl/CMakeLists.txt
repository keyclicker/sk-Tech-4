target_sources( engine-sources INTERFACE
	draw_arb2.cpp
	draw_common.cpp
	Image_gl.cpp
	MegaTexture.cpp
	qgl.cpp
	RenderBackendGL.cpp
	tr_backend.cpp
	tr_render.cpp
	tr_rendertools.cpp
)

target_compile_definitions( engine-sources INTERFACE SKTECH4_GL )
