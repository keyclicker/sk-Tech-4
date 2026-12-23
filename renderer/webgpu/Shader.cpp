// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../idlib/precompiled.h"
#pragma hdrstop

#include "webgpu_local.h"
#include "webgpu_shaders.h"

/*
==============================================================================

    Shaders.

    What OpenGL draws with its fixed functions has a shader here, in shaders/.
    What it draws with an ARB program goes through renderer/arb/, translated
    when a pair of programs is used for the first time.

==============================================================================
*/

namespace webgpu {

/*
================
CompileModule

for the shader with that id
================
*/
static WGPUShaderModule CompileModule(
	uint32_t id, const char *name, const std::string &text ) {
	WGPUShaderSourceWGSL source = WGPU_SHADER_SOURCE_WGSL_INIT;
	source.code = { text.data(), text.size() };

	WGPUShaderModuleDescriptor descriptor = WGPU_SHADER_MODULE_DESCRIPTOR_INIT;
	descriptor.nextInChain = &source.chain;
	descriptor.label = MakeString( name );

	BeginObject();
	const WGPUShaderModule module =
		wgpuDeviceCreateShaderModule( gpu.device, &descriptor );
	EndObject( id );

	return module;
}

/*
==============================================================================

    Built-in shaders

==============================================================================
*/

struct builtinDef_t {
	const char                *name;
	std::vector<const char *>  files;
	std::vector<int>           attributes;
	std::vector<textureKind_t> textures;
	const char                *fragmentEntry = "fragmentMain";
};

static shader_t builtins[static_cast<int>( builtin_t::COUNT )];

/*
================
BuiltinDef
================
*/
static const builtinDef_t &BuiltinDef( builtin_t shader ) {
	using enum textureKind_t;

	static const builtinDef_t defs[] = {
		{ "depth", { commonWgsl, depthWgsl }, { 0, 8 }, {}, "solidMain" },
		{ "depth, alpha tested", { commonWgsl, depthWgsl }, { 0, 8 },
			{ COLOR_2D }, "testedMain" },
		{ "stage", { commonWgsl, stage2dWgsl, stageWgsl }, { 0, 3, 8 },
			{ COLOR_2D } },
		{ "stage, cube map", { commonWgsl, stagecubeWgsl, stageWgsl },
			{ 0, 3, 8 }, { COLOR_CUBE } },
		{ "fog", { commonWgsl, fogWgsl }, { 0 }, { COLOR_2D, COLOR_2D } },
		{ "blend light", { commonWgsl, blendlightWgsl }, { 0 },
			{ COLOR_2D, COLOR_2D } },
		{ "flat", { commonWgsl, flatWgsl }, { 0 }, {} },
		{ "tool", { commonWgsl, toolWgsl }, { 0, 3, 8 }, { COLOR_2D } },
		{ "fill", { screenWgsl, fillWgsl }, {}, {} },
		{ "copy", { screenWgsl, copyWgsl }, {}, { COLOR_2D } },
		{ "show depth", { screenWgsl, showdepthWgsl }, {}, { DEPTH } },
		{ "show intensity", { screenWgsl, showintensityWgsl }, {},
			{ COLOR_2D } },
		{ "present", { screenWgsl, presentWgsl }, {}, { COLOR_2D } },
	};
	static_assert( std::size( defs ) == size_t( builtin_t::COUNT ) );

	return defs[static_cast<int>( shader )];
}

/*
================
BuiltinShader
================
*/
const shader_t &BuiltinShader( builtin_t which ) {
	shader_t &shader = builtins[static_cast<int>( which )];

	if ( shader.id ) {
		return shader;
	}

	const builtinDef_t &def = BuiltinDef( which );

	std::string text;
	for ( const char *file : def.files ) {
		text += file;
		text += "\n";
	}

	shader.id = NewObjectId();
	shader.vertex = shader.fragment =
		CompileModule( shader.id, def.name, text );
	shader.vertexEntry = "vertexMain";
	shader.fragmentEntry = def.fragmentEntry;

	for ( int attribute : def.attributes ) {
		shader.attributes |= arb::SlotBit( attribute );
	}
	std::copy(
		def.textures.begin(), def.textures.end(), shader.textures.begin() );

	return shader;
}

/*
==============================================================================

    ARB programs

==============================================================================
*/

struct program_t {
	std::string text;
	bool        valid = false;
};

struct programPair_t {
	bool     valid = false;
	shader_t shader = {};
};

// by slot, which are vertex or fragment programs by themselves
static std::unordered_map<int, program_t> programs;

// by the slots of both, or of the vertex program and FLAT_FRAGMENT
static std::unordered_map<uint64_t, programPair_t> programPairs;

// in the place of a fragment program
const int FLAT_FRAGMENT = -1;

static const char *flatFragmentWgsl = "@group(0) @binding(1)\n"
									  "var<uniform> color: vec4f;\n"
									  "\n"
									  "@fragment\n"
									  "fn main() -> @location(0) vec4f {\n"
									  "	return color;\n"
									  "}\n";

/*
================
ProgramOptions
================
*/
static arb::Options ProgramOptions() {
	arb::Options options;
	options.flipClipY = true;

	return options;
}

/*
================
ReleasePair
================
*/
static void ReleasePair( programPair_t &pair ) {
	if ( pair.valid ) {
		ForgetPipelines( pair.shader.id );
		wgpuShaderModuleRelease( pair.shader.vertex );
		wgpuShaderModuleRelease( pair.shader.fragment );
	}
}

/*
================
TextureKind
================
*/
static textureKind_t TextureKind( arb::TextureTarget target ) {
	switch ( target ) {
		case arb::TextureTarget::Cube: return textureKind_t::COLOR_CUBE;
		case arb::TextureTarget::Tex3D: return textureKind_t::COLOR_3D;
		default: return textureKind_t::COLOR_2D;
	}
}

/*
================
FillPair
================
*/
static void FillPair(
	programPair_t &pair, arb::Shader &vertex, arb::Shader &fragment ) {
	shader_t &shader = pair.shader;

	shader.id = NewObjectId();
	shader.vertex = CompileModule( shader.id, "vertex program", vertex.wgsl );
	shader.fragment =
		CompileModule( shader.id, "fragment program", fragment.wgsl );
	shader.vertexEntry = shader.fragmentEntry = arb::ENTRY_POINT.data();
	shader.attributes = vertex.attributes;
	shader.vertexParms = std::move( vertex.parameters );
	shader.fragmentParms = std::move( fragment.parameters );

	for ( const arb::TextureUse &use : fragment.textures ) {
		shader.textures[use.unit] = TextureKind( use.target );
	}

	pair.valid = true;
}

/*
================
BuildPair
================
*/
static programPair_t BuildPair( int vertexProgram, int fragmentProgram ) {
	programPair_t pair;

	const auto vertex = programs.find( vertexProgram );
	const auto fragment = programs.find( fragmentProgram );

	if ( vertex == programs.end() || !vertex->second.valid
		|| fragment == programs.end() || !fragment->second.valid ) {
		return pair;
	}

	auto result = arb::TranslatePair(
		vertex->second.text, fragment->second.text, ProgramOptions() );
	if ( !result ) {
		common->Warning( "programs %i and %i don't fit: %s", vertexProgram,
			fragmentProgram, result.error().message.c_str() );
		return pair;
	}

	FillPair( pair, result->vertex, result->fragment );

	return pair;
}

/*
================
BuildFlatPair
================
*/
static programPair_t BuildFlatPair( int vertexProgram ) {
	programPair_t pair;

	const auto vertex = programs.find( vertexProgram );
	if ( vertex == programs.end() || !vertex->second.valid ) {
		return pair;
	}

	// it has no varyings to pass on
	auto result =
		arb::TranslateVertex( vertex->second.text, ProgramOptions(), 0 );
	if ( !result ) {
		return pair;
	}

	arb::Shader fragment;
	fragment.wgsl = flatFragmentWgsl;
	FillPair( pair, *result, fragment );

	return pair;
}

/*
================
FindPair
================
*/
static const shader_t *FindPair( int vertexProgram, int fragmentProgram ) {
	const uint64_t key = ( static_cast<uint64_t>( vertexProgram ) << 32 )
		| static_cast<uint32_t>( fragmentProgram );

	auto found = programPairs.find( key );
	if ( found == programPairs.end() ) {
		found = programPairs
					.emplace( key,
						fragmentProgram == FLAT_FRAGMENT
							? BuildFlatPair( vertexProgram )
							: BuildPair( vertexProgram, fragmentProgram ) )
					.first;
	}

	const programPair_t &pair = found->second;
	return pair.valid && !IsBroken( pair.shader.id ) ? &pair.shader : NULL;
}

/*
================
ProgramShader
================
*/
const shader_t *ProgramShader( int vertexProgram, int fragmentProgram ) {
	return FindPair( vertexProgram, fragmentProgram );
}

/*
================
FlatProgramShader
================
*/
const shader_t *FlatProgramShader( int vertexProgram ) {
	return FindPair( vertexProgram, FLAT_FRAGMENT );
}

/*
================
ShutdownShaders
================
*/
void ShutdownShaders() {
	for ( auto &[key, pair] : programPairs ) {
		ReleasePair( pair );
	}
	programPairs.clear();
	programs.clear();

	for ( shader_t &shader : builtins ) {
		if ( shader.id ) {
			ForgetPipelines( shader.id );
			wgpuShaderModuleRelease( shader.vertex );
		}
		shader = {};
	}
}

} // namespace webgpu

using namespace webgpu;

/*
================
idRenderBackendWebGPU::LoadProgram
================
*/
bool idRenderBackendWebGPU::LoadProgram(
	programType_t type, int program, const char *text ) {
	const auto error = [&]() -> std::optional<arb::Error> {
		if ( type == programType_t::VERTEX ) {
			const auto shader = arb::TranslateVertex( text, ProgramOptions() );
			return shader ? std::nullopt : std::optional( shader.error() );
		}

		const auto shader = arb::TranslateFragment( text, ProgramOptions() );
		return shader ? std::nullopt : std::optional( shader.error() );
	}();

	if ( error ) {
		common->Printf(
			"\nline %i: %s\n", error->line, error->message.c_str() );
	}

	programs[program] = { text, !error };

	// what was made of the text before
	std::erase_if( programPairs, [&]( auto &entry ) {
		const int vertexProgram = static_cast<int>( entry.first >> 32 );
		const int fragmentProgram = static_cast<int>( entry.first );

		if ( vertexProgram != program && fragmentProgram != program ) {
			return false;
		}

		ReleasePair( entry.second );
		return true;
	} );

	return !error;
}
