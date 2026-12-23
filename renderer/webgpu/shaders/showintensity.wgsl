// The brightest channel of each pixel, from red at 0 through green at 128 to
// blue at 255. After screen.wgsl

@group(1) @binding(0) var scene: texture_2d<f32>;

@fragment
fn fragmentMain( @builtin(position) position: vec4f ) -> @location(0) vec4f {
	let color = textureLoad( scene, vec2u( position.xy ), 0 );
	let value = i32( round( max( color.r, max( color.g, color.b ) ) * 255.0 ) );

	var shade = vec3i( 0, 2 * ( 255 - value ), 2 * ( value - 128 ) );
	if ( value < 128 ) {
		shade = vec3i( 2 * ( 128 - value ), 2 * value, 0 );
	}

	// id's bytes overflow, so black stays black
	return vec4f( vec3f( shade & vec3i( 255 ) ) / 255.0, color.a );
}
