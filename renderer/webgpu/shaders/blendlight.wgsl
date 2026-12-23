// Lights that blend with the scene and don't look at the surface, after
// common.wgsl

struct BlendLight {
	mvp: array<vec4f, 4>,
	textureMatrix: array<vec4f, 2>,
	project: array<vec4f, 3>,	// s, t and q planes in the space of the surface
	falloff: vec4f,
	color: vec4f,
}

@group(0) @binding(0)
var<uniform> light: BlendLight;

@group(1) @binding(0) var lightImage: texture_2d<f32>;
@group(1) @binding(1) var lightSampler: sampler;
@group(1) @binding(2) var falloffImage: texture_2d<f32>;
@group(1) @binding(3) var falloffSampler: sampler;

struct Varyings {
	@invariant @builtin(position) position: vec4f,
	@location(0) coord: vec3f,
	@location(1) falloff: f32,
}

@vertex
fn vertexMain( @location(0) position: vec4f ) -> Varyings {
	let coord = vec4f(
		dot( position, light.project[0] ),
		dot( position, light.project[1] ),
		0.0,
		dot( position, light.project[2] ) );
	let st = transformCoord( coord, light.textureMatrix );

	var output: Varyings;
	output.position = clipPosition( transform( position, light.mvp ) );
	output.coord = vec3f( st, coord.w );
	output.falloff = dot( position, light.falloff );
	return output;
}

@fragment
fn fragmentMain( input: Varyings ) -> @location(0) vec4f {
	let st = input.coord.xy / input.coord.z;
	let falloff = vec2f( input.falloff, 0.5 );

	return light.color
		* textureSample( lightImage, lightSampler, st )
		* textureSample( falloffImage, falloffSampler, falloff );
}
