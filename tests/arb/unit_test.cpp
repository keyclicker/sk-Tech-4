// SPDX-License-Identifier: GPL-3.0-or-later
//
// Parsing, errors and reflection. What the WGSL computes is checked by
// webgpu_test.mjs.

#include <format>
#include <print>
#include <source_location>
#include <string>
#include <string_view>
#include <vector>

#include "ArbTranslator.h"

namespace {

using arb::SlotBit;
using arb::Varying;

int failures = 0;

void Check( bool condition, std::string_view what,
	std::source_location where = std::source_location::current() ) {
	if ( !condition ) {
		std::println( "{}: {}", where.line(), what );
		failures++;
	}
}

constexpr arb::SlotMask Bit( Varying varying, int offset = 0 ) {
	return SlotBit( static_cast<int>( varying ) + offset );
}

std::string Vertex( std::string_view body ) {
	return std::format( "!!ARBvp1.0\n{}\nEND\n", body );
}

std::string Fragment( std::string_view body ) {
	return std::format( "!!ARBfp1.0\n{}\nEND\n", body );
}

void ExpectVertex( std::string_view body,
	std::source_location            where = std::source_location::current() ) {
	const auto shader = arb::TranslateVertex( Vertex( body ) );
	Check( shader.has_value(), shader ? "" : shader.error().message, where );
}

void ExpectFragment( std::string_view body,
	std::source_location where = std::source_location::current() ) {
	const auto shader = arb::TranslateFragment( Fragment( body ) );
	Check( shader.has_value(), shader ? "" : shader.error().message, where );
}

template<typename Result>
void ExpectError( const Result &result, int line, std::string_view message,
	std::source_location where ) {
	if ( result ) {
		Check(
			false, std::format( "no error, expected '{}'", message ), where );
		return;
	}

	Check( result.error().line == line
			&& result.error().message.contains( message ),
		std::format( "got '{}' in line {}, expected '{}' in line {}",
			result.error().message, result.error().line, message, line ),
		where );
}

// The header is line 1, so the body starts at line 2.
void ExpectVertexError( std::string_view body, int line,
	std::string_view     message,
	std::source_location where = std::source_location::current() ) {
	ExpectError( arb::TranslateVertex( Vertex( body ) ), line, message, where );
}

void ExpectFragmentError( std::string_view body, int line,
	std::string_view     message,
	std::source_location where = std::source_location::current() ) {
	ExpectError(
		arb::TranslateFragment( Fragment( body ) ), line, message, where );
}

void TestGrammar() {
	// declarations
	ExpectVertex( "ATTRIB p = vertex.position; OUTPUT o = result.position;"
				  "ALIAS q = p; TEMP a, b; ADDRESS A0; MOV o, q;" );
	ExpectVertex( "PARAM a[3] = { program.env[0..1], { 1, 2 } };"
				  "MOV result.position, a[2];" );
	ExpectVertex( "PARAM a[] = { state.matrix.mvp, program.local[3], 1.5 };"
				  "MOV result.position, a[5];" );
	ExpectVertex( "PARAM a[2] = { state.matrix.program[1].invtrans.row[1..2] };"
				  "MOV result.position, a[0];" );
	ExpectVertex( "TEMP $odd_Name9; MOV $odd_Name9, -vertex.normal.x;" );

	// number spellings
	ExpectFragment( "MOV result.color, { 1, 1., .5, 1.5e-3 };" );
	ExpectFragment( "MOV result.color, { -1E+2, +.5, 1e40, 1e-3 };" );
	ExpectFragment( "MOV result.color.a, 0.5;" );
	ExpectFragment( "MOV result.color, -1;" );

	// optional names and indices
	ExpectVertex( "MOV result.color.front.secondary, vertex.color.secondary;"
				  "MOV result.color.back, vertex.color.primary.x;"
				  "MOV result.pointsize.x, vertex.weight.x;"
				  "MOV result.texcoord, vertex.texcoord;" );
	ExpectFragment( "MOV result.color, fragment.color.primary.bgra;"
					"TEX result.color, fragment.texcoord, texture, 2D;" );

	// whitespace and comments
	ExpectFragment( "MOV#comment ; END\r\nresult . color\t,\n{1} ;" );
}

void TestErrors() {
	ExpectFragmentError(
		"\nMOV result.color, nothing;", 3, "'nothing' is not declared" );
	ExpectFragmentError( "TEMP a;\nTEMP a;", 3, "declared twice" );
	ExpectFragmentError( "TEMP vertex;", 2, "reserved" );
	ExpectFragmentError( "FOO result.color, 1;", 2, "unknown instruction" );
	ExpectFragmentError( "MOV result.color, 1", 3, "expected ';'" );
	ExpectFragmentError( "MOV result.color, @;", 2, "unexpected character" );

	// each stage has its own instructions, bindings and options
	ExpectFragmentError( "ADDRESS A0;", 2, "unknown instruction" );
	ExpectFragmentError( "LOG result.color, 1.0.x;", 2, "unknown instruction" );
	ExpectFragmentError(
		"MOV result.color, vertex.color;", 2, "a fragment attribute" );
	ExpectVertexError(
		"LRP result.position, 1, 1, 1;", 2, "unknown instruction" );
	ExpectVertexError( "TEMP a; MOV_SAT a, 1;", 2, "unknown instruction" );
	ExpectVertexError( "OPTION ARB_fog_exp;", 2, "not supported" );
	ExpectVertexError( "OPTION NV_vertex_program2;", 2, "not supported" );

	// operands
	ExpectFragmentError( "TEMP a; RCP a, a;", 2, "a component" );
	ExpectFragmentError( "TEMP a; RCP a, a.xyzw;", 2, "one component" );
	ExpectFragmentError( "TEMP a; MOV a, a.xy;", 2, "a swizzle" );
	ExpectFragmentError( "TEMP a; MOV a, a.xgzw;", 2, "a swizzle" );
	ExpectFragmentError( "TEMP a; MOV a.yx, a;", 2, "a write mask" );
	ExpectFragmentError( "TEMP a; MOV a.xx, a;", 2, "a write mask" );
	ExpectFragmentError( "MOV fragment.color, 1;", 2, "not declared" );
	ExpectFragmentError( "PARAM p = 1; MOV p, 1;", 2, "can't be written" );
	ExpectFragmentError(
		"ATTRIB p = fragment.color; MOV p, 1;", 2, "can't be written" );
	ExpectFragmentError( "TEMP a; MOV a, result.color;", 2, "can't be read" );
	ExpectFragmentError(
		"OUTPUT o = result.color; MOV o, o;", 2, "can't be read" );

	// arrays
	ExpectVertexError(
		"PARAM a[2] = { program.env[0] };", 2, "has 1 elements, not 2" );
	ExpectVertexError( "PARAM a[1] = { program.env[0] };\nTEMP t;"
					   "MOV t, a[1];",
		3, "out of range" );
	ExpectVertexError( "PARAM a[] = { program.env[3..1] };", 2, "reversed" );
	ExpectVertexError( "PARAM a = state.matrix.mvp;", 2, "select one row" );
	ExpectVertexError( "PARAM a = { 1, 2, 3, 4, 5 };", 2, "at most 4" );

	// textures
	ExpectFragmentError( "TEX result.color, 0, texture[0], 2D;\n"
						 "TEX result.color, 0, texture[0], CUBE;",
		3, "two targets" );
	ExpectFragmentError(
		"TEX result.color, 0, texture[16], 2D;", 2, "out of range" );
	ExpectFragmentError(
		"TEX result.color, 0, texture[0], SHADOW2D;", 2, "not supported" );

	// options
	ExpectFragmentError(
		"OPTION ARB_fog_exp;\nOPTION ARB_fog_linear;", 3, "contradicts" );
	ExpectVertexError( "OPTION ARB_position_invariant;\n"
					   "MOV result.position, 1;",
		3, "position invariant" );

	// file structure
	const auto here = std::source_location::current();
	ExpectError(
		arb::TranslateFragment( "!!ARBvp1.0 END" ), 1, "no !!ARBfp1.0", here );
	ExpectError( arb::TranslateVertex( "\n\n!!ARBvp1.0\nTEMP a;\n" ), 5,
		"missing END", here );
	ExpectError( arb::TranslateVertex( "" ), 1, "no !!ARBvp1.0", here );
}

void TestReflection() {
	const auto pair = arb::TranslatePair(
		"!!ARBvp1.0 OPTION ARB_position_invariant;"
		"PARAM unused = program.env[9];"
		"MOV result.texcoord[1], vertex.attrib[8];"
		"MOV result.texcoord[2], program.env[4];"
		"ADD result.texcoord[3], program.env[4], program.local[0];"
		"END",
		"!!ARBfp1.0 TEMP a;"
		"TEX a, fragment.texcoord[1], texture[3], CUBE;"
		"TEX a, a, texture[0], 2D;"
		"KIL a;"
		"MOV result.depth.z, a.x;"
		"MUL result.color, a, fragment.color;"
		"END" );

	Check( pair.has_value(), "the pair translates" );

	if ( !pair ) {
		return;
	}

	const auto &[vertex, fragment] = *pair;

	// normal attributes alias generic ones
	Check( vertex.attributes == ( SlotBit( 0 ) | SlotBit( 8 ) ), "attributes" );

	// the interface is what the fragment program reads
	const arb::SlotMask interface =
		Bit( Varying::PrimaryColor ) | Bit( Varying::TexCoord0, 1 );
	Check( fragment.varyings == interface, "fragment varyings" );
	Check( vertex.varyings == interface, "vertex varyings" );

	// each parameter once, in order of use, unused ones not at all
	const auto &parameters = vertex.parameters;
	Check( parameters.size() == 6, "parameter count" );
	Check( arb::Describe( parameters[0] ) == "program.env[4]", "env" );
	Check( arb::Describe( parameters[1] ) == "program.local[0]", "local" );
	Check( arb::Describe( parameters[5] ) == "state.matrix.mvp.row[3]",
		"matrix row" );

	Check( fragment.textures == std::vector<arb::TextureUse> {
		{ 0, arb::TextureTarget::Tex2D },
		{ 3, arb::TextureTarget::Cube },
	}, "textures" );
	Check( fragment.writesDepth && fragment.discards, "fragment flags" );

	// a vertex program alone outputs all it writes
	const auto alone = arb::TranslateVertex(
		Vertex( "MOV result.texcoord[5], 1; MOV result.fogcoord, 1;" ) );
	Check( alone
			&& alone->varyings
				== ( Bit( Varying::TexCoord0, 5 ) | Bit( Varying::FogCoord ) ),
		"varyings of a lone vertex program" );
}

// Arrays with relative addressing get contiguous slots, literals included.
void TestRelativeArray() {
	const auto shader = arb::TranslateVertex( Vertex(
		"PARAM a[3] = { program.env[7], { 1, 2, 3, 4 }, program.env[2] };"
		"ADDRESS A0; ARL A0.x, vertex.position.x;"
		"MOV result.position, program.env[2];"
		"MOV result.position, a[A0.x + 1];"
		"MOV result.position, a[A0.x];" ) );

	Check( shader.has_value(), "relative addressing translates" );

	if ( !shader ) {
		return;
	}

	const auto &parameters = shader->parameters;
	Check( parameters.size() == 4, "one copy of the array" );
	Check(
		parameters[1].index == 7 && parameters[3].index == 2, "array order" );
	Check( parameters[2].kind == arb::ParameterKind::Literal
			&& parameters[2].value[3] == 4.0f,
		"literal in an array" );
}

void TestOptions() {
	arb::Options options;
	options.bindings = {
		.parameterGroup = 2,
		.vertexParameterBinding = 3,
		.fragmentParameterBinding = 4,
		.textureGroup = 1,
		.firstTextureBinding = 5,
		.firstSamplerBinding = 21,
		.unitStride = 1,
	};
	options.flipFragmentPosition = true;

	const auto shader = arb::TranslateFragment(
		Fragment( "TEX result.color, fragment.position, texture[2], 2D;" ),
		options );

	Check( shader.has_value(), "options translate" );

	if ( !shader ) {
		return;
	}

	Check( shader->wgsl.contains( "@group(2) @binding(4)" ), "parameters" );
	Check( shader->wgsl.contains( "@group(1) @binding(7)" ), "texture" );
	Check( shader->wgsl.contains( "@group(1) @binding(23)" ), "sampler" );
	Check(
		shader->parameters.back().kind == arb::ParameterKind::RenderTargetSize,
		"target size" );
}

} // namespace

int main() {
	TestGrammar();
	TestErrors();
	TestReflection();
	TestRelativeArray();
	TestOptions();

	std::println( "{}", failures ? "FAILED" : "passed" );
	return failures ? 1 : 0;
}
