// Geometry of the debug tools, after common.wgsl

struct Tool {
	mvp: array<vec4f, 4>,
}

@group(0) @binding(0)
var<uniform> tool: Tool;

@group(1) @binding(0) var image: texture_2d<f32>;
@group(1) @binding(1) var imageSampler: sampler;

struct Varyings {
	@invariant @builtin(position) position: vec4f,
	@location(0) color: vec4f,
	@location(1) st: vec2f,
}

@vertex
fn vertexMain( @location(0) position: vec4f, @location(3) color: vec4f,
	@location(8) st: vec2f ) -> Varyings {
	let clip = transform( position, tool.mvp );

	return Varyings( clipPosition( clip ), color, st );
}

@fragment
fn fragmentMain( input: Varyings ) -> @location(0) vec4f {
	return textureSample( image, imageSampler, input.st ) * input.color;
}
