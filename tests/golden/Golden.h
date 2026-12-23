#ifndef __GOLDEN_H__
#define __GOLDEN_H__

#include "../Test.h"

/*
===============================================================================

	Golden tests

	The program is the headless engine with the content of tests/data. A
	test has the engine do something and compares the text that comes out
	with a file in tests/golden/expected, to the last bit: Clang with
	sanitizers and an optimized GCC build agree on all of it.

	With GOLDEN_UPDATE=1 in the environment a 64-bit build writes the files
	instead. Read the diff before you commit it.

	The web build has 32 bits, and compares with the same files. What depends
	on the size of a pointer by design is left out there.

===============================================================================
*/

class idGolden {
public:
	static constexpr bool	IS_64_BIT = sizeof( void * ) == 8;

							// run a console command now
	static void				Command( const char *text );

							// run the main loop, a frame is a tic
	static void				Frames( int count );

							// press or let go of a key, for the next frame
	static void				Key( int key, bool down );

							// run a command that loads a map, until it has
	static void				ChangeMap( const char *command );

							// compile a map of tests/data and play it
	static void				CompileMap( const char *name );
	static void				PlayMap( const char *name );

							// everything the engine prints in between
	static void				BeginLog();
	static idStr			EndLog();

							// a file from the save path or the game data
	static idStr			ReadFile( const char *name );

							// the simulation as text
	static idStr			GameState();

							// base or d3xp
	static const char *		Game();

							// with a file in tests/golden/expected
	static void				Compare( const char *file, int line,
								const char *name, const idStr &actual );

							// long texts, says only what is different
	static void				CompareText( const char *file, int line,
								const char *name, const char *actual,
								const char *expected );
};

#define CHECK_GOLDEN( name, actual )										\
	idGolden::Compare( __FILE__, __LINE__, name, actual )

#define CHECK_SAME_TEXT( actual, expected )									\
	idGolden::CompareText( __FILE__, __LINE__, #actual, actual, expected )

#endif /* !__GOLDEN_H__ */
