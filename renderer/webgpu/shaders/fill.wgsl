// A color over the whole viewport, after screen.wgsl

@group(0) @binding(0)
var<uniform> color: vec4f;

@fragment
fn fragmentMain() -> @location(0) vec4f {
	return color;
}
