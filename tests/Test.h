#ifndef __TEST_H__
#define __TEST_H__

/*
===============================================================================

	Tests

	A test is a function that registers itself. The program runs the tests
	whose name starts with its argument, ctest runs it once per group.

===============================================================================
*/

class idTest {
public:
	using function_t = void (*)();

					idTest( const char *name, function_t function );

					// run the tests whose name starts with prefix,
					// return the number of failures or -1 if there are none
	static int		Run( const char *prefix );

					// report a failed check and keep going
	static void		Fail( const char *file, int line, const char *what );

private:
	const char *	name;
	function_t		function;
	idTest *		next;

	static idTest *	first;
	static int		numFailed;
};

#define TEST( group, name )													\
	static void Test_##group##_##name();									\
	static idTest test_##group##_##name(									\
		#group "." #name, Test_##group##_##name );							\
	static void Test_##group##_##name()

#define CHECK( x )															\
	do {																	\
		if ( !( x ) ) {														\
			idTest::Fail( __FILE__, __LINE__, #x );							\
		}																	\
	} while ( 0 )

#endif /* !__TEST_H__ */
