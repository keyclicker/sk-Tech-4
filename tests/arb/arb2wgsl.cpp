// SPDX-License-Identifier: GPL-3.0-or-later
//
// Translates ARB programs from files and prints the result as JSON, for the
// WebGPU test and for looking at the output by hand.
//
//	arb2wgsl [options] vertex file
//	arb2wgsl [options] fragment file
//	arb2wgsl [options] pair vertex-file fragment-file

#include <cstdio>
#include <format>
#include <fstream>
#include <iterator>
#include <optional>
#include <print>
#include <string>
#include <string_view>
#include <vector>

#include "ArbTranslator.h"

namespace {

std::string Quote( std::string_view text ) {
	std::string result = "\"";

	for ( const char c : text ) {
		if ( c == '"' || c == '\\' ) {
			result += '\\';
			result += c;
		} else if ( static_cast<unsigned char>( c ) < 0x20 ) {
			result += std::format( "\\u{:04x}", static_cast<int>( c ) );
		} else {
			result += c;
		}
	}

	return result + '"';
}

std::string ParameterJson( const arb::Parameter &parameter ) {
	const bool  isLiteral = parameter.kind == arb::ParameterKind::Literal;
	const auto &v = parameter.value;

	return std::format( R"({{"name":{},"value":{}}})",
		Quote( arb::Describe( parameter ) ),
		isLiteral ? std::format( "[{},{},{},{}]", v[0], v[1], v[2], v[3] )
				  : "null" );
}

std::string_view TargetName( arb::TextureTarget target ) {
	switch ( target ) {
		case arb::TextureTarget::Tex1D: return "1D";
		case arb::TextureTarget::Tex2D: return "2D";
		case arb::TextureTarget::Tex3D: return "3D";
		case arb::TextureTarget::Cube: return "CUBE";
		case arb::TextureTarget::Rect: return "RECT";
	}

	return "";
}

std::string ShaderJson( const arb::Shader &shader ) {
	std::string parameters;
	std::string textures;

	for ( const auto &parameter : shader.parameters ) {
		parameters += parameters.empty() ? "" : ",";
		parameters += ParameterJson( parameter );
	}

	for ( const auto &[unit, target] : shader.textures ) {
		textures += textures.empty() ? "" : ",";
		textures += std::format(
			R"({{"unit":{},"target":"{}"}})", unit, TargetName( target ) );
	}

	return std::format( R"({{"wgsl":{},"attributes":{},"varyings":{},)"
						R"("parameters":[{}],"textures":[{}],)"
						R"("writesDepth":{},"discards":{}}})",
		Quote( shader.wgsl ), shader.attributes, shader.varyings, parameters,
		textures, shader.writesDepth, shader.discards );
}

std::optional<std::string> ReadFile( const std::string &path ) {
	std::ifstream file( path, std::ios::binary );

	if ( !file ) {
		return std::nullopt;
	}

	return std::string( std::istreambuf_iterator<char>( file ), {} );
}

int Fail( const arb::Error &error ) {
	std::println( stderr, "{} program, line {}: {}",
		error.stage == arb::Stage::Vertex ? "vertex" : "fragment", error.line,
		error.message );
	return 1;
}

int Usage() {
	std::println( stderr,
		"usage: arb2wgsl [--flip-clip-y] [--flip-fragment-position]\n"
		"                vertex FILE | fragment FILE | pair FILE FILE" );
	return 2;
}

} // namespace

int main( int argc, char **argv ) {
	arb::Options             options;
	std::vector<std::string> arguments;

	for ( const std::string argument : std::vector( argv + 1, argv + argc ) ) {
		if ( argument == "--flip-clip-y" ) {
			options.flipClipY = true;
		} else if ( argument == "--flip-fragment-position" ) {
			options.flipFragmentPosition = true;
		} else {
			arguments.push_back( argument );
		}
	}

	if ( arguments.size() < 2 ) {
		return Usage();
	}

	// the same file may serve both stages
	const std::string &mode = arguments.front();
	const auto         first = ReadFile( arguments[1] );
	const auto         second = ReadFile( arguments.back() );

	if ( !first || !second ) {
		std::println( stderr, "can't read the program" );
		return 1;
	}

	if ( mode == "pair" ) {
		const auto pair = arb::TranslatePair( *first, *second, options );

		if ( !pair ) {
			return Fail( pair.error() );
		}

		std::println( R"({{"vertex":{},"fragment":{}}})",
			ShaderJson( pair->vertex ), ShaderJson( pair->fragment ) );
		return 0;
	}

	if ( mode != "vertex" && mode != "fragment" ) {
		return Usage();
	}

	const auto shader = mode == "vertex"
		? arb::TranslateVertex( *first, options )
		: arb::TranslateFragment( *first, options );

	if ( !shader ) {
		return Fail( shader.error() );
	}

	std::println( R"({{"{}":{}}})", mode, ShaderJson( *shader ) );
	return 0;
}
