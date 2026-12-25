# The game as a folder for any web server: dapple-www/ in the build folder

set( www ${CMAKE_BINARY_DIR}/dapple-www )
set( content ${CMAKE_CURRENT_SOURCE_DIR}/../dapple )
file( GLOB files CONFIGURE_DEPENDS *.html *.css *.js *.svg *.png )
file( GLOB_RECURSE packed CONFIGURE_DEPENDS ${content}/* )

add_custom_command( OUTPUT ${www}/dapple.pk4
	COMMAND ${CMAKE_COMMAND} -E make_directory ${www}
	COMMAND ${CMAKE_COMMAND} -E rm -f ${www}/dapple.pk4
	COMMAND ${CMAKE_COMMAND} -E chdir ${content}
		${CMAKE_COMMAND} -E tar cf ${www}/dapple.pk4 --format=zip .
	DEPENDS ${packed}
	COMMENT "Packing dapple.pk4"
)

# the engine and what starts it are those of the page of the engine
add_custom_target( dapple-page
	COMMAND ${CMAKE_COMMAND} -E copy_if_different ${files}
		${PROJECT_SOURCE_DIR}/web/page/engine.js
		${PROJECT_SOURCE_DIR}/web/page/packs.js
		$<TARGET_FILE:sktech4>
		$<TARGET_FILE_DIR:sktech4>/sktech4.wasm
		${www}
	DEPENDS ${www}/dapple.pk4
)
add_dependencies( dapple-page sktech4 )
