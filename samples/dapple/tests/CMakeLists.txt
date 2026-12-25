# The whole game, played without a window. In a browser it is played by hand:
# node samples/dapple/tests/page_test.mjs build/web-dapple/dapple-www
add_test( NAME dapple-play
	COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/play_test.py
		$<TARGET_FILE:sk4> )
