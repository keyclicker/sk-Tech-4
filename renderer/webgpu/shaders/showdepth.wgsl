// The bytes of the depth values as colors, as id's tool draws the floats that
// OpenGL reads back. After screen.wgsl

@group(1) @binding(0) var depth: texture_depth_2d;

@fragment
fn fragmentMain( @builtin(position) position: vec4f ) -> @location(0) vec4f {
	let value = textureLoad( depth, vec2u( position.xy ), 0 );

	return unpack4x8unorm( bitcast<u32>( value ) );
}
