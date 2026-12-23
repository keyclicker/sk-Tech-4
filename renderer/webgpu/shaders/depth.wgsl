// The depth fill, after common.wgsl

struct Depth {
	mvp: array<vec4f, 4>,
	textureMatrix: array<vec4f, 2>,
	color: vec4f,
	clipPlane: vec4f,			// of a mirror, alpha is 0 where it is below 0.5
	alphaReference: f32,
	screen: f32,				// 1 for texture coordinates from the screen
}

@group(0) @binding(0)
var<uniform> depth: Depth;

@group(1) @binding(0) var image: texture_2d<f32>;
@group(1) @binding(1) var imageSampler: sampler;

struct Varyings {
	@invariant @builtin(position) position: vec4f,
	@location(0) coord: vec3f,
	@location(1) clipDistance: f32,
}

@vertex
fn vertexMain( @location(0) position: vec4f,
	@location(8) texCoord: vec4f ) -> Varyings {
	let clip = transform( position, depth.mvp );
	let screen = vec4f( clip.xy, 0.0, clip.w );
	let coord = select( texCoord, screen, depth.screen != 0.0 );
	let st = transformCoord( coord, depth.textureMatrix );

	var output: Varyings;
	output.position = clipPosition( clip );
	output.coord = vec3f( st, coord.w );
	output.clipDistance = dot( position, depth.clipPlane );
	return output;
}

fn visible( color: vec4f, clipDistance: f32 ) -> vec4f {
	return vec4f( color.rgb, select( 0.0, color.a, clipDistance >= 0.5 ) );
}

@fragment
fn solidMain( input: Varyings ) -> @location(0) vec4f {
	return visible( depth.color, input.clipDistance );
}

@fragment
fn testedMain( input: Varyings ) -> @location(0) vec4f {
	let st = input.coord.xy / input.coord.z;
	let texel = textureSample( image, imageSampler, st );
	let color = visible( texel * depth.color, input.clipDistance );

	if ( color.a <= depth.alphaReference ) {
		discard;
	}

	return color;
}
