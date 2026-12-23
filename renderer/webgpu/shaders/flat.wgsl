// Geometry in one color, after common.wgsl

struct Flat {
	mvp: array<vec4f, 4>,
	color: vec4f,
}

@group(0) @binding(0)
var<uniform> flat: Flat;

@vertex
fn vertexMain( @location(0) position: vec4f )
	-> @invariant @builtin(position) vec4f {
	return clipPosition( transform( position, flat.mvp ) );
}

@fragment
fn fragmentMain() -> @location(0) vec4f {
	return flat.color;
}
