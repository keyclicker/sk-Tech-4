// The finished scene, the right way up, after screen.wgsl

struct Present {
	size: vec2f,			// of the surface
	brightness: f32,
	power: f32,				// 1 / gamma
}

@group(0) @binding(0)
var<uniform> present: Present;

@group(1) @binding(0) var scene: texture_2d<f32>;

@fragment
fn fragmentMain( @builtin(position) position: vec4f ) -> @location(0) vec4f {
	let size = textureDimensions( scene );
	let st = position.xy / present.size;
	let flipped = vec2f( st.x, 1.0 - st.y ) * vec2f( size );
	let texel = min( vec2u( flipped ), size - 1u );

	let color = textureLoad( scene, texel, 0 ).rgb;
	let bright = saturate( color * present.brightness );

	return vec4f( pow( bright, vec3f( present.power ) ), 1.0 );
}
