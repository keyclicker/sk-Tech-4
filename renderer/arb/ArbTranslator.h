// SPDX-License-Identifier: GPL-3.0-or-later
//
// Translates ARB_vertex_program and ARB_fragment_program assembly to WGSL,
// so glprogs/*.vfp from id and from mods run on WebGPU unmodified.
//
// Text goes in, WGSL plus reflection comes out. Nothing here touches a
// graphics API or keeps state.
//
//	auto pair = arb::TranslatePair( file, file );
//
//	if ( !pair ) {
//		Warn( pair.error().line, pair.error().message );
//	}
//
//
// Binding convention
// ------------------
// Every group and binding number can be changed through BindingLayout.
//
//	group 0  binding 0             vertex parameters, uniform
//	         binding 1             fragment parameters, uniform
//	group 1  binding 2 * unit      texture of that unit
//	         binding 2 * unit + 1  its sampler
//
// A module declares only what it uses. A parameter block is a packed
// array<vec4f, N>: slot i holds Shader::parameters[i] at byte 16 * i, and
// the backend fills it by walking that list. program.env and program.local
// are separate for the two stages, exactly like in GL.
//
// Vertex attributes use the generic slot as their location, and all are
// vec4f. Conventional names alias them as the ARB spec lists, which the
// engine relies on: vertex.texcoord[0] is vertex.attrib[8]. Vertex formats
// with fewer components are filled up with (0, 0, 0, 1) by WebGPU.
//
// Varyings have fixed locations, see Varying, all vec4f with perspective
// interpolation. So any vertex shader, a handwritten one included, can
// feed any translated fragment shader if it writes the locations listed
// in Shader::varyings. The pipeline's fragment state has one color target,
// location 0.
//
//
// Coordinate conventions
// ----------------------
// Clip space: GL keeps z in [-w, w], WebGPU in [0, w]. The vertex epilogue
// remaps it (Options::remapDepth).
//
// Window space: GL counts rows from the bottom, WebGPU from the top. This
// shows in fragment.position and in copies of the frame (_currentRender).
// The backend picks one of two ways:
//
//	1. Set Options::flipClipY: draw the scene upside down to an offscreen
//	   texture and flip it when presenting. Row 0 is the bottom one, as in
//	   GL, so fragment.position, copies of the frame and distortion
//	   directions all match GL. Swap the front face. Recommended.
//	2. Set Options::flipFragmentPosition: draw upright. fragment.position
//	   is converted with the RenderTargetSize parameter, but copies of the
//	   frame must be flipped before a program samples them by it.
//
// Depth passes: position invariant programs have to hit the depth of the
// depth prepass exactly. Handwritten shaders match if they declare
// @invariant position and compute each component the same way, before the
// same epilogue: dot( attribute 0, mvp row ).
//
//
// What GL leaves undefined
// ------------------------
// - Results never written, and those components only, are (0, 0, 0, 1).
// - RCP, RSQ, LG2 and POW give the largest finite float, not infinity, at
//   their poles. So normalizing a zero vector yields zero, not NaN.
// - LG2 and POW use the absolute value of a negative operand.
//
//
// Limits
// ------
// - state.material, light, lightmodel, lightprod, texgen and point, and
//   vertex.matrixindex are errors: the engine never sets them.
// - result.pointsize and result.color.back are accepted and dropped.
// - Vendor options (NV_*, ATI_*) and SHADOW targets are errors.
// - Resource limits of 2004 hardware are not enforced.

#pragma once

#include <array>
#include <cstdint>
#include <expected>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace arb {

inline constexpr int MAX_ATTRIBUTES = 16;
inline constexpr int MAX_TEXCOORDS = 8;
inline constexpr int MAX_TEXTURE_UNITS = 16;

// name of the entry point in every translated module
inline constexpr std::string_view ENTRY_POINT = "main";

enum class Stage {
	Vertex,
	Fragment
};

// Interpolated values. The enumerator is the @location.
enum class Varying {
	PrimaryColor,
	SecondaryColor,
	FogCoord,
	TexCoord0,

	Count = TexCoord0 + MAX_TEXCOORDS
};

// bit n is attribute slot n or Varying n
using SlotMask = std::uint32_t;

constexpr SlotMask SlotBit( int slot ) {
	return SlotMask{ 1 } << slot;
}

enum class ParameterKind {
	Env,       // program.env[index]
	Local,     // program.local[index]
	MatrixRow, // a row of a transformed matrix
	FogColor,
	FogParams,        // density, start, end, 1 / ( end - start )
	DepthRange,       // near, far, far - near, 0
	ClipPlane,        // eye space plane number index
	TexEnvColor,      // constant color of texture unit index
	RenderTargetSize, // width, height, 0, 0 in pixels
	Literal           // always Parameter::value
};

enum class Matrix {
	ModelView,
	Projection,
	ModelViewProjection,
	Texture,
	Program
};

enum class MatrixForm {
	Plain,
	Inverse,
	Transpose,
	InverseTranspose
};

// What one vec4f slot of a parameter block holds.
struct Parameter {
	ParameterKind kind = ParameterKind::Literal;
	int           index = 0;

	// MatrixRow only. index selects among several matrices of one name.
	// Rows are those of M in M * v: row r of a column-major array m is
	// ( m[r], m[4 + r], m[8 + r], m[12 + r] ).
	Matrix     matrix = Matrix::ModelView;
	MatrixForm form = MatrixForm::Plain;
	int        row = 0;

	// Literal only
	std::array<float, 4> value{};

	bool operator==( const Parameter & ) const = default;
};

enum class TextureTarget {
	Tex1D, // bind a texture_2d with one row
	Tex2D,
	Tex3D,
	Cube,
	Rect // a texture_2d, texel coordinates are converted
};

struct TextureUse {
	int           unit = 0;
	TextureTarget target = TextureTarget::Tex2D;

	bool operator==( const TextureUse & ) const = default;
};

struct Shader {
	Stage       stage = Stage::Vertex;
	std::string wgsl;

	SlotMask                attributes = 0; // vertex only
	SlotMask                varyings = 0;   // written or read
	std::vector<Parameter>  parameters;     // block layout, by slot
	std::vector<TextureUse> textures;       // by unit, fragment only

	bool writesDepth = false;
	bool discards = false;
};

struct ShaderPair {
	Shader vertex;
	Shader fragment;
};

struct BindingLayout {
	int parameterGroup = 0;
	int vertexParameterBinding = 0;
	int fragmentParameterBinding = 1;

	int textureGroup = 1;
	int firstTextureBinding = 0;
	int firstSamplerBinding = 1;
	int unitStride = 2;
};

struct Options {
	BindingLayout bindings;

	bool remapDepth = true;
	bool flipClipY = false;
	bool flipFragmentPosition = false;
};

struct Error {
	Stage       stage = Stage::Vertex;
	int         line = 0; // 1-based, in the text passed in
	std::string message;
};

// The text may be a whole file: like the engine's loader, these start at the
// header of the wanted stage and stop at END, so a .vfp works for both.
//
// The vertex shader outputs the varyings in consumed, which must cover what
// the fragment shader of the pipeline reads. By default these are all the
// program writes.
std::expected<Shader, Error> TranslateVertex( std::string_view text,
	const Options                                             &options = {},
	std::optional<SlotMask> consumed = std::nullopt );

std::expected<Shader, Error> TranslateFragment(
	std::string_view text, const Options &options = {} );

// Translate both, with a vertex shader that outputs what the fragment shader
// reads, no more and no less.
std::expected<ShaderPair, Error> TranslatePair( std::string_view vertexText,
	std::string_view fragmentText, const Options &options = {} );

// ARB spelling of a parameter, like "state.matrix.mvp.row[0]".
std::string Describe( const Parameter &parameter );

} // namespace arb
