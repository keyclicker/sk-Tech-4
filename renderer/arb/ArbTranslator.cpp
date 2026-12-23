// SPDX-License-Identifier: GPL-3.0-or-later

#include "ArbTranslator.h"

#include <format>

#include "ArbLexer.h"
#include "ArbParser.h"
#include "WgslEmitter.h"

namespace arb {

namespace {

std::expected<Program, Error> Parse( std::string_view text, Stage stage ) {
	auto tokens = Tokenize( text, stage );

	if ( !tokens ) {
		return std::unexpected( std::move( tokens ).error() );
	}

	return idArbParser( std::move( *tokens ), stage ).Parse();
}

std::string_view MatrixName( Matrix matrix ) {
	switch ( matrix ) {
		case Matrix::ModelView:				return "modelview";
		case Matrix::Projection:			return "projection";
		case Matrix::ModelViewProjection:	return "mvp";
		case Matrix::Texture:				return "texture";
		case Matrix::Program:				return "program";
	}

	return "";
}

std::string_view FormSuffix( MatrixForm form ) {
	switch ( form ) {
		case MatrixForm::Plain:				return "";
		case MatrixForm::Inverse:			return ".inverse";
		case MatrixForm::Transpose:			return ".transpose";
		case MatrixForm::InverseTranspose:	return ".invtrans";
	}

	return "";
}

std::string DescribeMatrixRow( const Parameter &parameter ) {
	const bool unique = parameter.matrix == Matrix::Projection
		|| parameter.matrix == Matrix::ModelViewProjection;

	return std::format( "state.matrix.{}{}{}.row[{}]",
		MatrixName( parameter.matrix ),
		unique ? "" : std::format( "[{}]", parameter.index ),
		FormSuffix( parameter.form ), parameter.row );
}

}  // namespace

std::expected<Shader, Error> TranslateVertex( std::string_view text,
		const Options &options, std::optional<SlotMask> consumed ) {
	return Parse( text, Stage::Vertex ).transform(
		[&]( const Program &program ) {
			return idWgslEmitter( program, options, consumed ).Emit();
		} );
}

std::expected<Shader, Error> TranslateFragment( std::string_view text,
		const Options &options ) {
	return Parse( text, Stage::Fragment ).transform(
		[&]( const Program &program ) {
			return idWgslEmitter( program, options ).Emit();
		} );
}

std::expected<ShaderPair, Error> TranslatePair( std::string_view vertexText,
		std::string_view fragmentText, const Options &options ) {
	auto fragment = TranslateFragment( fragmentText, options );

	if ( !fragment ) {
		return std::unexpected( std::move( fragment ).error() );
	}

	auto vertex = TranslateVertex( vertexText, options, fragment->varyings );

	if ( !vertex ) {
		return std::unexpected( std::move( vertex ).error() );
	}

	return ShaderPair { std::move( *vertex ), std::move( *fragment ) };
}

std::string Describe( const Parameter &parameter ) {
	const int index = parameter.index;

	switch ( parameter.kind ) {
		case ParameterKind::Env:
			return std::format( "program.env[{}]", index );
		case ParameterKind::Local:
			return std::format( "program.local[{}]", index );
		case ParameterKind::MatrixRow:
			return DescribeMatrixRow( parameter );
		case ParameterKind::FogColor:
			return "state.fog.color";
		case ParameterKind::FogParams:
			return "state.fog.params";
		case ParameterKind::DepthRange:
			return "state.depth.range";
		case ParameterKind::ClipPlane:
			return std::format( "state.clip[{}].plane", index );
		case ParameterKind::TexEnvColor:
			return std::format( "state.texenv[{}].color", index );
		case ParameterKind::RenderTargetSize:
			return "render target size";
		case ParameterKind::Literal: {
			const auto &v = parameter.value;
			return std::format( "{{ {}, {}, {}, {} }}",
				v[0], v[1], v[2], v[3] );
		}
	}

	return "";
}

}  // namespace arb
