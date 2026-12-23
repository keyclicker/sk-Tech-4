// SPDX-License-Identifier: GPL-3.0-or-later
//
// Programs with the color they have to produce, one per tricky rule of the
// ARB specs. The expected values are worked out by hand.
//
// A case:
//	vertex, fragment	bodies of the programs, or { text } with options
//	flags				options of arb2wgsl
//	parameters			values by ARB name
//	attributes			constant values by generic slot
//	textures			by unit: size [ width, height, depth ] and one RGBA
//						array per texel, or mips, a list of those
//	depth				z of the triangle in clip space, w is 1
//	pixel				which one of the 4x4 target to read, row 0 on top
//	expect				RGBA. null is any value, a function is a predicate
//	expectDepth			value in the depth buffer

export const CLEAR = [ 9, 9, 9, 9 ];

const A = [ 1.5, -2.25, 0.5, 4 ];
const B = [ 2, 3, -1, 0.5 ];
const C = [ -1, 0.25, 8, -3 ];

const ENV = {
	'program.env[0]': A,
	'program.env[1]': B,
	'program.env[2]': C,
};

const TINY = Math.exp( -0.5 );

// Fragment instructions on uniforms, with a, b and c declared.
function op( name, body, expect, more = {} ) {
	return {
		name,
		fragment: `
			PARAM a = program.env[0];
			PARAM b = program.env[1];
			PARAM c = program.env[2];
			TEMP r, s;
			${body}`,
		parameters: ENV,
		expect,
		...more,
	};
}

// Vertex programs, with the result in texcoord 0.
function vertexOp( name, body, expect, more = {} ) {
	return {
		name,
		vertex: { text: `!!ARBvp1.0
			OPTION ARB_position_invariant;
			PARAM a = program.env[0];
			PARAM b = program.env[1];
			PARAM c = program.env[2];
			OUTPUT o = result.texcoord[0];
			TEMP r, s;
			ADDRESS A0;
			${body}
			END` },
		fragment: 'MOV result.color, fragment.texcoord[0];',
		parameters: ENV,
		expect,
		...more,
	};
}

const BLACK = [ 0, 0, 0, 1 ];
const RED = [ 1, 0, 0, 1 ];
const GREEN = [ 0, 1, 0, 1 ];
const BLUE = [ 0, 0, 1, 1 ];
const WHITE = [ 1, 1, 1, 1 ];

const QUAD = { size: [ 2, 2, 1 ], texels: [ RED, GREEN, BLUE, WHITE ] };

const MIPS = {
	size: [ 4, 4, 1 ],
	mips: [
		Array( 16 ).fill( RED ),
		Array( 4 ).fill( GREEN ),
		[ BLUE ],
	],
};

// faces in the order +x -x +y -y +z -z
const CUBE = {
	size: [ 1, 1, 6 ],
	texels: [ RED, GREEN, BLUE, WHITE, BLACK, [ 1, 1, 0, 1 ] ],
};

const VOLUME = { size: [ 1, 1, 2 ], texels: [ RED, GREEN ] };

const arithmetic = [
	op( 'ABS', 'ABS result.color, a;', [ 1.5, 2.25, 0.5, 4 ] ),
	op( 'ADD', 'ADD result.color, a, b;', [ 3.5, 0.75, -0.5, 4.5 ] ),
	op( 'CMP takes the second below zero',
		'CMP result.color, c, a, b;', [ 1.5, 3, -1, 4 ] ),
	op( 'CMP takes the third at zero',
		'CMP result.color, 0, a, b;', B ),
	op( 'COS replicates', 'COS result.color, a.x;',
		Array( 4 ).fill( Math.cos( 1.5 ) ) ),
	op( 'DP3 ignores w and replicates', 'DP3 result.color, a, b;',
		Array( 4 ).fill( -4.25 ) ),
	op( 'DP4', 'DP4 result.color, a, b;', Array( 4 ).fill( -2.25 ) ),
	op( 'DPH takes w of the second', 'DPH result.color, a, b;',
		Array( 4 ).fill( -3.75 ) ),
	op( 'DST', 'DST result.color, a, b;', [ 1, -6.75, 0.5, 0.5 ] ),
	op( 'EX2', 'EX2 result.color, a.x;',
		Array( 4 ).fill( 2 ** 1.5 ) ),
	op( 'FLR rounds down', 'FLR result.color, a;', [ 1, -3, 0, 4 ] ),
	op( 'FRC of a negative', 'FRC result.color, a;', [ 0.5, 0.75, 0.5, 0 ] ),
	op( 'LG2', 'LG2 result.color, c.z;', [ 3, 3, 3, 3 ] ),
	op( 'LG2 of zero is finite',
		'MOV r, 0; LG2 r.x, r.x; MUL result.color, r.x, 0;', [ 0, 0, 0, 0 ] ),
	op( 'LRP', 'LRP result.color, { 0, 1, 0.25, 2 }, a, b;',
		[ 2, -2.25, -0.625, 7.5 ] ),
	op( 'MAD', 'MAD result.color, a, b, c;', [ 2, -6.5, 7.5, -1 ] ),
	op( 'MAX', 'MAX result.color, a, b;', [ 2, 3, 0.5, 4 ] ),
	op( 'MIN', 'MIN result.color, a, b;', [ 1.5, -2.25, -1, 0.5 ] ),
	op( 'MUL', 'MUL result.color, a, b;', [ 3, -6.75, -0.5, 2 ] ),
	op( 'SCS puts cosine in x', 'SCS result.color.xy, a.x;',
		[ Math.cos( 1.5 ), Math.sin( 1.5 ), 0, 1 ] ),
	op( 'SGE holds for equal', 'SGE result.color, a, { 2, -2.25, 0, 5 };',
		[ 0, 1, 1, 0 ] ),
	op( 'SLT fails for equal', 'SLT result.color, a, { 2, -2.25, 0, 5 };',
		[ 1, 0, 0, 1 ] ),
	op( 'SIN', 'SIN result.color, a.x;', Array( 4 ).fill( Math.sin( 1.5 ) ) ),
	op( 'SUB', 'SUB result.color, a, b;', [ -0.5, -5.25, 1.5, 3.5 ] ),
	op( 'SWZ', 'SWZ result.color, a, -y, 0, 1, -x;', [ 2.25, 0, 1, -1.5 ] ),
	op( 'SWZ negates constants too', 'SWZ result.color, a, -1, w, 1, -0;',
		[ -1, 4, 1, 0 ] ),
	op( 'XPD', 'XPD result.color.xyz, a, b;', [ 0.75, 2.5, 9, 1 ] ),
];

const poles = [
	op( 'RCP replicates', 'RCP result.color, a.w;',
		[ 0.25, 0.25, 0.25, 0.25 ] ),
	op( 'RCP of a negative', 'RCP result.color, -a.w;',
		Array( 4 ).fill( -0.25 ) ),
	op( 'RCP of zero is huge',
		'MOV r, 0; RCP r, r.x; MUL result.color, r, 1e-30;',
		Array( 4 ).fill( ( x ) => x > 1e8 && Number.isFinite( x ) ) ),
	op( 'zero times RCP of zero is zero',
		'MOV r, 0; RCP s, r.x; MUL result.color, r, s;', [ 0, 0, 0, 0 ] ),
	op( 'RCP of a constant zero compiles',
		'PARAM zero = 0; RCP r, zero.x; MUL result.color, r, zero;',
		[ 0, 0, 0, 0 ] ),
	op( 'constants may overflow',
		'PARAM big = 3e38; MUL r, big, big; SLT result.color, r, 0;',
		[ 0, 0, 0, 0 ] ),
	op( 'the largest number compiles',
		'SGE result.color, 1e99, 3.4e38;', WHITE ),
	op( 'RSQ', 'RSQ result.color, a.w;', Array( 4 ).fill( 0.5 ) ),
	op( 'RSQ takes the absolute value', 'RSQ result.color, -a.w;',
		Array( 4 ).fill( 0.5 ) ),
	op( 'normalizing a zero vector gives zero', `
		MOV r, 0;
		DP3 s, r, r;
		RSQ s, s.x;
		MUL result.color, r, s;`, [ 0, 0, 0, 0 ] ),
	op( 'POW', 'POW result.color, a.w, b.y;', Array( 4 ).fill( 64 ) ),
	op( 'POW of zero to zero is one',
		'MOV r, 0; POW result.color, r.x, r.y;', WHITE ),
	op( 'POW of zero is zero',
		'MOV r, 0; POW result.color, r.x, a.x;', [ 0, 0, 0, 0 ] ),
	op( 'LIT', 'LIT result.color, { 0.5, 3, 7, 2 };', [ 1, 0.5, 9, 1 ] ),
	op( 'LIT without diffuse has no specular',
		'LIT result.color, { -0.5, 3, 7, 2 };', [ 1, 0, 0, 1 ] ),
	op( 'LIT clamps a negative specular',
		'LIT result.color, { 0.5, -3, 7, 2 };', [ 1, 0.5, 0, 1 ] ),
	op( 'LIT takes zero to zero as one',
		'LIT result.color, { 0.5, 0, 7, 0 };', [ 1, 0.5, 1, 1 ] ),
	op( 'LIT clamps the exponent to 128',
		'LIT result.color, { 1, 1.01, 0, 500 };',
		[ 1, 1, 1.01 ** 128, 1 ] ),
];

const operands = [
	op( 'a partial write keeps the rest',
		'MOV r, a; MOV r.xz, b; MOV result.color, r;', [ 2, -2.25, -1, 4 ] ),
	op( 'an instruction can read what it writes',
		'MOV r, a; MOV r.xy, r.yxzw; MOV result.color, r;',
		[ -2.25, 1.5, 0.5, 4 ] ),
	op( 'swizzle with a full write',
		'MOV r, a; MOV r, -r.wzyx; MOV result.color, r;',
		[ -4, -0.5, 2.25, -1.5 ] ),
	op( 'rgba names', 'MOV r, a; MOV r.ga, b.bgra; MOV result.color, r;',
		[ 1.5, 3, 0.5, 0.5 ] ),
	op( '_SAT', 'ADD_SAT result.color, a, 0.1;', [ 1, 0, 0.6, 1 ] ),
	op( '_SAT on a replicated result', 'DP4_SAT result.color.xyz, a, b;',
		BLACK ),
	op( 'a scalar constant fills all', 'MOV result.color, -0.5;',
		Array( 4 ).fill( -0.5 ) ),
	op( 'a short vector is filled with 0, 0, 1',
		'PARAM p = { 0.5 }; MOV result.color, p;', [ 0.5, 0, 0, 1 ] ),
	op( 'two components', 'MOV result.color, { 3, 4 };', [ 3, 4, 0, 1 ] ),
	op( 'an array element',
		'PARAM p[3] = { program.env[1..2], 7 };'
		+ 'ADD result.color, p[1], p[2];', [ 6, 7.25, 15, 4 ] ),
	op( 'unwritten result components',
		'MOV result.color.y, 0.5;', [ 0, 0.5, 0, 1 ] ),
	op( 'env and local differ',
		'SUB result.color, program.local[0], program.env[0];',
		[ 0.5, 0.25, 0.5, 0 ],
		{ parameters: { ...ENV, 'program.local[0]': [ 2, -2, 1, 4 ] } } ),
];

// The coordinates are constants here, so every sample is of mip 0.
const textures = [
	op( 'TEX 2D', 'TEX result.color, { 0.75, 0.25 }, texture[3], 2D;',
		GREEN, { textures: { 3: QUAD } } ),
	op( 'TEX ignores w', 'TEX result.color, { 0.25, 0.75, 0, 9 },'
		+ 'texture[0], 2D;', BLUE, { textures: { 0: QUAD } } ),
	op( 'TXP divides by w', 'TXP result.color, { 1.5, 0.5, 0, 2 },'
		+ 'texture[0], 2D;', GREEN, { textures: { 0: QUAD } } ),
	op( 'TEX 1D ignores t', 'TEX result.color, { 0.75, 9 },'
		+ 'texture[0], 1D;', GREEN,
		{ textures: { 0: { size: [ 2, 1, 1 ], texels: [ RED, GREEN ] } } } ),
	op( 'TXP 1D', 'TXP result.color, { 3, 9, 9, 4 }, texture[0], 1D;',
		GREEN,
		{ textures: { 0: { size: [ 2, 1, 1 ], texels: [ RED, GREEN ] } } } ),
	op( 'TEX RECT takes texels', 'TEX result.color, { 0.5, 1.5 },'
		+ 'texture[0], RECT;', BLUE, { textures: { 0: QUAD } } ),
	op( 'TXP RECT', 'TXP result.color, { 3, 1, 0, 2 }, texture[0], RECT;',
		GREEN, { textures: { 0: QUAD } } ),
	op( 'TEX 3D', 'TEX result.color, { 0.5, 0.5, 0.75 }, texture[0], 3D;',
		GREEN, { textures: { 0: VOLUME } } ),
	op( 'TXP 3D', 'TXP result.color, { 1, 1, 1.5, 2 }, texture[0], 3D;',
		GREEN, { textures: { 0: VOLUME } } ),
	op( 'TEX CUBE +y', 'TEX result.color, { 0.1, 5, -0.2 },'
		+ 'texture[0], CUBE;', BLUE, { textures: { 0: CUBE } } ),
	op( 'TEX CUBE -x', 'TEX result.color, { -3, 1, 1 },'
		+ 'texture[0], CUBE;', GREEN, { textures: { 0: CUBE } } ),
	op( 'TEX _SAT with a mask', 'MOV r, a;'
		+ 'TEX_SAT r.xw, { 0.75, 0.25 }, texture[0], 2D;'
		+ 'MOV result.color, r;', [ 0, -2.25, 0.5, 1 ],
		{ textures: { 0: QUAD } } ),
	op( 'TEX has no bias', 'MUL r, fragment.position, { 0.25, 0.25, 0, 9 };'
		+ 'MOV r.w, 2; TEX result.color, r, texture[0], 2D;', RED,
		{ textures: { 0: MIPS } } ),
	op( 'TXB biases by w', 'MUL r, fragment.position, 0.25;'
		+ 'MOV r.w, 1; TXB result.color, r, texture[0], 2D;', GREEN,
		{ textures: { 0: MIPS } } ),
	op( 'TXB by two mips', 'MUL r, fragment.position, 0.25;'
		+ 'MOV r.w, 2; TXB result.color, r, texture[0], 2D;', BLUE,
		{ textures: { 0: MIPS } } ),
];

// Every other column dies, so derivatives after KIL need helper invocations.
const KILL_COLUMNS = `
	MUL r.x, fragment.position.x, 0.5;
	FRC r.x, r.x;
	SUB r, r.x, 0.5;
	KIL r;
	MUL r, fragment.position, 0.25;
	MOV r.w, 1;
	TXB result.color, r, texture[0], 2D;`;

const fragments = [
	op( 'KIL on one negative component',
		'KIL { 1, 1, -0.001, 1 }; MOV result.color, 1;', CLEAR ),
	op( 'KIL spares zero', 'KIL 0; MOV result.color, 1;', WHITE ),
	op( 'KIL, a dead pixel', KILL_COLUMNS, CLEAR,
		{ textures: { 0: MIPS }, pixel: [ 0, 1 ] } ),
	op( 'KIL, mips of a live pixel', KILL_COLUMNS, GREEN,
		{ textures: { 0: MIPS }, pixel: [ 1, 1 ] } ),

	op( 'fragment.position has row 0 on top',
		'MOV result.color, fragment.position;', [ 1.5, 2.5, 0.75, 1 ],
		{ pixel: [ 1, 2 ], depth: 0.5 } ),
	op( 'fragment.position in GL rows',
		'MOV result.color, fragment.position;', [ 1.5, 1.5, 0.75, 1 ],
		{
			pixel: [ 1, 2 ],
			depth: 0.5,
			flags: [ '--flip-fragment-position' ],
		} ),

	op( 'result.depth is z',
		'MOV result.color, 1; MOV result.depth, { 0.1, 0.2, 0.3, 0.4 };',
		WHITE, { expectDepth: 0.3 } ),
	op( 'result.depth is clamped',
		'MOV result.color, 1; MOV result.depth.z, 1.5;',
		WHITE, { expectDepth: 1 } ),
];

function fog( name, option, factor, more = {} ) {
	const mix = ( color, fogColor ) => color * factor
		+ fogColor * ( 1 - factor );

	return {
		name,
		vertex: 'MOV result.position, vertex.position;'
			+ 'MOV result.fogcoord, { 5, 77, 77, 77 };',
		fragment: { text: `!!ARBfp1.0
			OPTION ${option};
			OPTION ARB_precision_hint_nicest;
			MOV result.color, { 1.5, 0.5, 0, 0.25 };
			END` },
		parameters: {
			'state.fog.color': [ 0, 1, 0.5, 1 ],
			'state.fog.params': [ 0.1, 4, 8, 0.25 ],
		},
		// clamped before fog, and alpha has none
		expect: [ mix( 1, 0 ), mix( 0.5, 1 ), mix( 0, 0.5 ), 0.25 ],
		...more,
	};
}

const fogs = [
	fog( 'linear fog', 'ARB_fog_linear', 0.75 ),
	fog( 'exponential fog', 'ARB_fog_exp', TINY ),
	fog( 'squared exponential fog', 'ARB_fog_exp2', Math.exp( -0.25 ) ),
];

const BONES = `PARAM bones[5] = {
	program.env[0..1], { 5, 6, 7, 8 }, program.local[3],
	state.matrix.projection.row[1]
};`;

const BONE_VALUES = {
	...ENV,
	'program.local[3]': [ 11, 12, 13, 14 ],
	'state.matrix.projection.row[1]': [ 21, 22, 23, 24 ],
};

const vertices = [
	vertexOp( 'EXP', 'EXP o, a.y;',
		[ 0.125, 0.75, 2 ** -2.25, 1 ] ),
	vertexOp( 'LOG', 'MUL r, a.w, -3; LOG o, r.x;',
		[ 3, 1.5, Math.log2( 12 ), 1 ] ),
	vertexOp( 'LOG of a power of two', 'LOG o, c.z;', [ 3, 1, 3, 1 ] ),
	vertexOp( 'LOG of zero',
		'MOV r, 0; LOG r, r.x; MUL r.xz, r, 1e-30; MOV o, r;',
		[ ( x ) => x < -1e8, 1, ( x ) => x < -1e8, 1 ] ),

	vertexOp( 'ARL rounds down, positive offset',
		`${BONES} ARL A0.x, a.y; MOV o, bones[A0.x + 5];`,
		[ 5, 6, 7, 8 ], { parameters: BONE_VALUES } ),
	vertexOp( 'negative offset',
		`${BONES} ARL A0.x, a.w; MOV o, bones[A0.x - 1];`,
		[ 11, 12, 13, 14 ], { parameters: BONE_VALUES } ),
	vertexOp( 'relative with sign and swizzle',
		`${BONES} ARL A0.x, a.w; MOV o, -bones[A0.x].wzyx;`,
		[ -24, -23, -22, -21 ], { parameters: BONE_VALUES } ),
	vertexOp( 'absolute and relative in one program',
		`${BONES} ARL A0.x, a.x; SUB o, bones[A0.x], bones[2];`,
		[ -3, -3, -8, -7.5 ], { parameters: BONE_VALUES } ),

	vertexOp( 'names alias generic attributes', `
		MOV o.x, vertex.attrib[8].x;
		MOV o.y, vertex.texcoord[0].y;
		MOV o.z, vertex.normal.x;
		MOV o.w, vertex.attrib[2].y;`,
		[ 1, 2, 3, 4 ],
		{ attributes: { 8: [ 1, 2, 0, 1 ], 2: [ 3, 4, 0, 1 ] } } ),
	vertexOp( 'unwritten varyings', 'MOV o.y, 0.5;', [ 0, 0.5, 0, 1 ] ),
	vertexOp( 'a varying the vertex program lacks',
		'MOV result.texcoord[1], 5;', [ 0, 0, 0, 1 ] ),
	vertexOp( 'vertex colors are clamped', 'MOV result.color, a;',
		[ 1, 0, 0.5, 1 ],
		{ fragment: 'MOV result.color, fragment.color;' } ),
	vertexOp( 'back colors change nothing', `
		MOV result.color, 0.5;
		MOV result.color.back, 1;
		MOV result.pointsize, 9;`, Array( 4 ).fill( 0.5 ),
		{ fragment: 'MOV result.color, fragment.color;' } ),
	vertexOp( 'secondary color', 'MOV result.color.secondary, 0.25;',
		Array( 4 ).fill( 0.25 ),
		{ fragment: 'MOV result.color, fragment.color.secondary;' } ),
	vertexOp( 'fog coordinate', 'MOV result.fogcoord, a;', [ 1.5, 0, 0, 1 ],
		{ fragment: 'MOV result.color, fragment.fogcoord;' } ),

	// clip space
	vertexOp( 'the near plane is depth 0', 'MOV o, 1;', WHITE,
		{ depth: -1, expectDepth: 0 } ),
	vertexOp( 'the middle is depth 0.5', 'MOV o, 1;', WHITE,
		{ depth: 0, expectDepth: 0.5 } ),
	vertexOp( 'the far plane is depth 1', 'MOV o, 1;', WHITE,
		{ depth: 0.9999, expectDepth: 0.99995 } ),
	vertexOp( 'clip y up is the top row', 'MOV o, vertex.position;',
		[ -0.75, 0.75, 0, 1 ], { pixel: [ 0, 0 ] } ),
	vertexOp( 'flipped clip y is the bottom row', 'MOV o, vertex.position;',
		[ -0.75, -0.75, 0, 1 ],
		{ pixel: [ 0, 0 ], flags: [ '--flip-clip-y' ] } ),
	{
		name: 'a transform written out',
		vertex: `
			PARAM mvp[4] = { state.matrix.mvp };
			DP4 result.position.x, vertex.position, mvp[0];
			DP4 result.position.y, vertex.position, mvp[1];
			DP4 result.position.z, vertex.position, mvp[2];
			DP4 result.position.w, vertex.position, mvp[3];`,
		fragment: 'MOV result.color, fragment.position;',
		// scale all by 2: same place, but 1 / w is 0.5
		parameters: {
			'state.matrix.mvp.row[0]': [ 2, 0, 0, 0 ],
			'state.matrix.mvp.row[1]': [ 0, 2, 0, 0 ],
			'state.matrix.mvp.row[2]': [ 0, 0, 2, 0 ],
			'state.matrix.mvp.row[3]': [ 0, 0, 0, 2 ],
		},
		pixel: [ 3, 0 ],
		expect: [ 3.5, 0.5, 0.5, 0.5 ],
	},
];

export const CASES = [
	...arithmetic,
	...poles,
	...operands,
	...textures,
	...fragments,
	...fogs,
	...vertices,
];
