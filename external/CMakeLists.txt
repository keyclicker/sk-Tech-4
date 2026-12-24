# Vendored codecs, see docs/third-party.md

add_library( stb STATIC
	stb/stb_image.c
	stb/stb_image_write.c
	stb/stb_truetype.c
	stb/stb_vorbis.c
)

target_include_directories( stb SYSTEM PUBLIC stb )

# only what the engine reads: whole Ogg Vorbis files and JPEGs, from memory
target_compile_definitions( stb PUBLIC
	STB_VORBIS_NO_STDIO
	STB_VORBIS_NO_PUSHDATA_API
	STBI_NO_STDIO
	STBI_ONLY_JPEG
	STBI_WRITE_NO_STDIO
)

target_link_libraries( stb PRIVATE m )

add_library( miniz STATIC miniz/miniz.c )

target_include_directories( miniz SYSTEM PUBLIC miniz )

# Fetched, see docs/decisions.md 10

if( SKTECH4_CLIENT )
	include( sdl.cmake )
endif()

if( SKTECH4_CLIENT AND SKTECH4_WEBGPU )
	include( wgpu.cmake )
endif()
