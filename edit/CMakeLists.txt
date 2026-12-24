# The editing API: operations on projects and content, for sk4, the editor and
# scripts. See docs/cli.md.
#
# A library on top of the engine, which doesn't know it. The executable brings
# the engine, a test what stands in for it.

add_library( edit STATIC
	EditError.cpp
	Json.cpp
)
target_link_libraries( edit PUBLIC idlib )
