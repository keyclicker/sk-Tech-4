# The engine as a guest of a program that has a device of its own: starting it,
# and what such programs show alike. See docs/editor.md

if( NOT SKTECH4_EDITOR )
	return()
endif()

add_library( host STATIC
	HostEngine.cpp
	HostMaterials.cpp
	HostPoses.cpp
	../cli/ToolEngine.cpp
)
target_link_libraries( host PUBLIC edit )

add_library( host-webgpu STATIC webgpu/HostDevice.cpp )
target_link_libraries( host-webgpu PUBLIC host toolkit-webgpu )
