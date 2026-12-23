// A part of the scene, after screen.wgsl. The last row and column repeat.

struct Copy {
	origin: vec2i,
	size: vec2i,
}

@group(0) @binding(0)
var<uniform> copy: Copy;

@group(1) @binding(0) var scene: texture_2d<f32>;

@fragment
fn fragmentMain( @builtin(position) position: vec4f ) -> @location(0) vec4f {
	let limit = vec2i( textureDimensions( scene ) ) - 1;
	let texel = copy.origin + min( vec2i( position.xy ), copy.size - 1 );
	let color = textureLoad( scene, clamp( texel, vec2i( 0 ), limit ), 0 );

	// OpenGL copies to a texture without alpha
	return vec4f( color.rgb, 1.0 );
}
