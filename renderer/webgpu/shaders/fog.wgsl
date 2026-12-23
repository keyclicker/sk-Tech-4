// Fog lights, after common.wgsl

struct Fog {
	mvp: array<vec4f, 4>,
	color: vec4f,
	distance: vec4f,			// planes in the space of the surface
	enter: vec4f,
	viewEnter: f32,				// the same for the whole view
}

@group(0) @binding(0)
var<uniform> fog: Fog;

@group(1) @binding(0) var fogImage: texture_2d<f32>;
@group(1) @binding(1) var fogSampler: sampler;
@group(1) @binding(2) var enterImage: texture_2d<f32>;
@group(1) @binding(3) var enterSampler: sampler;

struct Varyings {
	@invariant @builtin(position) position: vec4f,
	@location(0) distance: f32,
	@location(1) enter: f32,
}

@vertex
fn vertexMain( @location(0) position: vec4f ) -> Varyings {
	var output: Varyings;
	output.position = clipPosition( transform( position, fog.mvp ) );
	output.distance = dot( position, fog.distance );
	output.enter = dot( position, fog.enter );
	return output;
}

@fragment
fn fragmentMain( input: Varyings ) -> @location(0) vec4f {
	let distance = vec2f( input.distance, 0.5 );
	let enter = vec2f( fog.viewEnter, input.enter );

	return fog.color
		* textureSample( fogImage, fogSampler, distance )
		* textureSample( enterImage, enterSampler, enter );
}
