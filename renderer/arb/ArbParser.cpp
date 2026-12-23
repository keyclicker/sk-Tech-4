// SPDX-License-Identifier: GPL-3.0-or-later

#include "ArbParser.h"

#include <algorithm>
#include <bit>
#include <charconv>
#include <format>
#include <functional>
#include <tuple>
#include <utility>

namespace arb {

namespace {

// Far above any implementation limit, low enough for a uniform block.
constexpr int MAX_PROGRAM_PARAMETERS = 1024;
constexpr int MAX_MATRICES = 32;
constexpr int MAX_CLIP_PLANES = 32;

// Just below the largest float, whose shortest decimal form rounds up and is
// rejected by WGSL compilers.
constexpr double MAX_NUMBER = 3.4e38;

// Range of the offset in array[A0.x + offset].
constexpr int MAX_ADDRESS_OFFSET = 64;

// generic slots the conventional vertex attributes alias
constexpr int SLOT_POSITION = 0;
constexpr int SLOT_WEIGHT = 1;
constexpr int SLOT_NORMAL = 2;
constexpr int SLOT_PRIMARY_COLOR = 3;
constexpr int SLOT_SECONDARY_COLOR = 4;
constexpr int SLOT_FOGCOORD = 5;
constexpr int SLOT_TEXCOORD0 = 8;

constexpr unsigned IN_VERTEX = 1;
constexpr unsigned IN_FRAGMENT = 2;
constexpr unsigned IN_BOTH = IN_VERTEX | IN_FRAGMENT;

struct InstructionInfo {
	std::string_view name;
	Opcode           opcode;
	unsigned         stages;
	bool             scalar; // sources need a single component
};

constexpr InstructionInfo INSTRUCTIONS[] = {
	{ "ABS", Opcode::Abs, IN_BOTH, false },
	{ "ADD", Opcode::Add, IN_BOTH, false },
	{ "ARL", Opcode::Arl, IN_VERTEX, true },
	{ "CMP", Opcode::Cmp, IN_FRAGMENT, false },
	{ "COS", Opcode::Cos, IN_FRAGMENT, true },
	{ "DP3", Opcode::Dp3, IN_BOTH, false },
	{ "DP4", Opcode::Dp4, IN_BOTH, false },
	{ "DPH", Opcode::Dph, IN_BOTH, false },
	{ "DST", Opcode::Dst, IN_BOTH, false },
	{ "EX2", Opcode::Ex2, IN_BOTH, true },
	{ "EXP", Opcode::Exp, IN_VERTEX, true },
	{ "FLR", Opcode::Flr, IN_BOTH, false },
	{ "FRC", Opcode::Frc, IN_BOTH, false },
	{ "KIL", Opcode::Kil, IN_FRAGMENT, false },
	{ "LG2", Opcode::Lg2, IN_BOTH, true },
	{ "LIT", Opcode::Lit, IN_BOTH, false },
	{ "LOG", Opcode::Log, IN_VERTEX, true },
	{ "LRP", Opcode::Lrp, IN_FRAGMENT, false },
	{ "MAD", Opcode::Mad, IN_BOTH, false },
	{ "MAX", Opcode::Max, IN_BOTH, false },
	{ "MIN", Opcode::Min, IN_BOTH, false },
	{ "MOV", Opcode::Mov, IN_BOTH, false },
	{ "MUL", Opcode::Mul, IN_BOTH, false },
	{ "POW", Opcode::Pow, IN_BOTH, true },
	{ "RCP", Opcode::Rcp, IN_BOTH, true },
	{ "RSQ", Opcode::Rsq, IN_BOTH, true },
	{ "SCS", Opcode::Scs, IN_FRAGMENT, true },
	{ "SGE", Opcode::Sge, IN_BOTH, false },
	{ "SIN", Opcode::Sin, IN_FRAGMENT, true },
	{ "SLT", Opcode::Slt, IN_BOTH, false },
	{ "SUB", Opcode::Sub, IN_BOTH, false },
	{ "SWZ", Opcode::Mov, IN_BOTH, false },
	{ "TEX", Opcode::Tex, IN_FRAGMENT, false },
	{ "TXB", Opcode::Txb, IN_FRAGMENT, false },
	{ "TXP", Opcode::Txp, IN_FRAGMENT, false },
	{ "XPD", Opcode::Xpd, IN_BOTH, false },
};

const InstructionInfo *FindInstruction( std::string_view name, Stage stage ) {
	const unsigned bit = stage == Stage::Vertex ? IN_VERTEX : IN_FRAGMENT;
	const auto     info =
		std::ranges::find( INSTRUCTIONS, name, &InstructionInfo::name );

	if ( info == std::end( INSTRUCTIONS ) || !( info->stages & bit ) ) {
		return nullptr;
	}

	return info;
}

/*
Component letters come from one of two sets. Programs can't mix them in one
suffix, so return the set too.
*/
struct Component {
	int  index;
	bool isColor;
};

std::optional<Component> FindComponent( char letter ) {
	constexpr std::string_view POSITION = "xyzw";
	constexpr std::string_view COLOR = "rgba";

	if ( const auto i = POSITION.find( letter ); i != std::string_view::npos ) {
		return Component{ static_cast<int>( i ), false };
	}

	if ( const auto i = COLOR.find( letter ); i != std::string_view::npos ) {
		return Component{ static_cast<int>( i ), true };
	}

	return std::nullopt;
}

std::optional<std::vector<int>> FindComponents( std::string_view letters ) {
	std::vector<int>    indices;
	std::optional<bool> isColor;

	for ( const char letter : letters ) {
		const auto component = FindComponent( letter );

		if ( !component
			|| isColor.value_or( component->isColor ) != component->isColor ) {
			return std::nullopt;
		}

		isColor = component->isColor;
		indices.push_back( component->index );
	}

	return indices;
}

Register VaryingRegister( Varying varying, int offset = 0 ) {
	return { RegisterFile::Varying, std::to_underlying( varying ) + offset };
}

Register AttributeRegister( int slot ) {
	return { RegisterFile::Attribute, slot };
}

// Varyings and the position are results in one stage and inputs in the other.
bool IsReadable( const Register &reg, Stage stage ) {
	switch ( reg.file ) {
		case RegisterFile::Temporary:
		case RegisterFile::Attribute: return true;
		case RegisterFile::Varying:
		case RegisterFile::Position: return stage == Stage::Fragment;
		default: return false;
	}
}

bool IsWritable( const Register &reg, Stage stage ) {
	return reg.file == RegisterFile::Temporary
		|| ( reg.file != RegisterFile::Address && !IsReadable( reg, stage ) );
}

Parameter MatrixRow( Matrix matrix, int row ) {
	return {
		.kind = ParameterKind::MatrixRow,
		.matrix = matrix,
		.row = row,
	};
}

Swizzle Replicate( Selector selector ) {
	return { selector, selector, selector, selector };
}

} // namespace

idArbParser::idArbParser( std::vector<Token> tokens, Stage stage )
	: tokens( std::move( tokens ) ) {
	program.stage = stage;
}

std::expected<Program, Error> idArbParser::Parse() {
	while ( Peek().IsName( "OPTION" ) ) {
		ParseOption();
	}

	while ( Peek().kind != TokenKind::End ) {
		ParseStatement();
	}

	if ( positionInvariant ) {
		AppendPositionTransform();
	}

	if ( fog != Fog::None ) {
		AppendFog();
	}

	if ( error ) {
		return std::unexpected( std::move( *error ) );
	}

	std::ranges::sort( program.textures, {}, &TextureUse::unit );
	return std::move( program );
}

/*
====================================================================

TOKENS

====================================================================
*/

// The End token is never passed.
Token idArbParser::Take() {
	const Token token = Peek();

	if ( token.kind != TokenKind::End ) {
		cursor++;
	}

	return token;
}

bool idArbParser::AcceptSymbol( char symbol ) {
	if ( !Peek().IsSymbol( symbol ) ) {
		return false;
	}

	cursor++;
	return true;
}

/*
Take ".name". Anything else after the dot is left alone, for it may be a
swizzle: vertex.color.primary and vertex.color.x start the same.
*/
bool idArbParser::AcceptMember( std::string_view name ) {
	if ( !Peek().IsSymbol( '.' ) || !tokens[cursor + 1].IsName( name ) ) {
		return false;
	}

	cursor += 2;
	return true;
}

void idArbParser::ExpectSymbol( char symbol ) {
	if ( !AcceptSymbol( symbol ) ) {
		FailUnexpected( std::format( "'{}'", symbol ) );
	}
}

std::string_view idArbParser::ExpectName( std::string_view what ) {
	if ( Peek().kind != TokenKind::Name ) {
		FailUnexpected( what );
		return {};
	}

	return Take().text;
}

std::string_view idArbParser::ExpectMember( std::string_view what ) {
	ExpectSymbol( '.' );
	return ExpectName( what );
}

// An integer from 0 to limit - 1.
int idArbParser::ExpectInteger( int limit ) {
	if ( Peek().kind != TokenKind::Integer ) {
		FailUnexpected( "an integer" );
		return 0;
	}

	const std::string_view text = Peek().text;
	int                    value = 0;
	const auto [end, status] =
		std::from_chars( text.data(), text.data() + text.size(), value );

	if ( status != std::errc{} || value >= limit ) {
		Fail( std::format(
			"{} is out of range, the maximum is {}", text, limit - 1 ) );
		return 0;
	}

	Take();
	return value;
}

int idArbParser::ExpectIndex( int limit ) {
	ExpectSymbol( '[' );
	const int index = ExpectInteger( limit );
	ExpectSymbol( ']' );
	return index;
}

int idArbParser::OptionalIndex( int limit ) {
	return Peek().IsSymbol( '[' ) ? ExpectIndex( limit ) : 0;
}

// [first] or [first..last], both inclusive.
std::pair<int, int> idArbParser::ExpectIndexRange( int limit ) {
	ExpectSymbol( '[' );
	const int first = ExpectInteger( limit );
	int       last = first;

	if ( Peek().kind == TokenKind::Range ) {
		Take();
		last = ExpectInteger( limit );

		if ( last < first ) {
			Fail( std::format( "range {}..{} is reversed", first, last ) );
			last = first;
		}
	}

	ExpectSymbol( ']' );
	return { first, last };
}

float idArbParser::ExpectNumber() {
	const Token &token = Peek();

	if ( token.kind != TokenKind::Integer && token.kind != TokenKind::Float ) {
		FailUnexpected( "a number" );
		return 0.0f;
	}

	const std::string_view text = Take().text;
	double                 value = 0.0;
	const auto [end, status] =
		std::from_chars( text.data(), text.data() + text.size(), value );

	if ( status != std::errc{} ) {
		Fail( std::format( "number {} is out of range", text ) );
		return 0.0f;
	}

	// WGSL has no way to write infinity
	return static_cast<float>( std::min( value, MAX_NUMBER ) );
}

float idArbParser::ExpectSignedNumber() {
	const bool  negative = AcceptMinus();
	const float value = ExpectNumber();
	return negative ? -value : value;
}

// Take an optional sign and tell if it was a minus.
bool idArbParser::AcceptMinus() {
	if ( AcceptSymbol( '-' ) ) {
		return true;
	}

	AcceptSymbol( '+' );
	return false;
}

void idArbParser::Fail( std::string message ) {
	if ( error ) {
		return;
	}

	error = Error{ program.stage, Peek().line, std::move( message ) };
	cursor = tokens.size() - 1;
}

void idArbParser::FailUnexpected( std::string_view expected ) {
	Fail( std::format( "expected {}, found '{}'", expected, Peek().text ) );
}

/*
====================================================================

STATEMENTS

====================================================================
*/

void idArbParser::ParseOption() {
	Take();

	const std::string_view name = Peek().text;
	const bool             isFragment = program.stage == Stage::Fragment;

	const auto setOnce = [&]( auto &option, auto value ) {
		if ( option != decltype( value ){} ) {
			Fail( std::format( "option {} contradicts another", name ) );
		}

		option = value;
	};

	if ( !isFragment && name == "ARB_position_invariant" ) {
		positionInvariant = true;
	} else if ( isFragment
		&& ( name == "ARB_precision_hint_fastest"
			|| name == "ARB_precision_hint_nicest" ) ) {
		setOnce( precisionHint, true ); // WGSL has one precision
	} else if ( isFragment && name == "ARB_fog_linear" ) {
		setOnce( fog, Fog::Linear );
	} else if ( isFragment && name == "ARB_fog_exp" ) {
		setOnce( fog, Fog::Exp );
	} else if ( isFragment && name == "ARB_fog_exp2" ) {
		setOnce( fog, Fog::Exp2 );
	} else {
		Fail( std::format( "option '{}' is not supported", name ) );
	}

	Take();
	ExpectSymbol( ';' );
}

void idArbParser::ParseStatement() {
	const Token &keyword = Peek();

	if ( keyword.IsName( "ATTRIB" ) ) {
		ParseAttrib();
	} else if ( keyword.IsName( "OUTPUT" ) ) {
		ParseOutput();
	} else if ( keyword.IsName( "ALIAS" ) ) {
		ParseAlias();
	} else if ( keyword.IsName( "PARAM" ) ) {
		ParseParam();
	} else if ( keyword.IsName( "TEMP" ) ) {
		ParseTemp();
	} else if ( keyword.IsName( "ADDRESS" )
		&& program.stage == Stage::Vertex ) {
		ParseAddress();
	} else if ( keyword.IsName( "OPTION" ) ) {
		Fail( "OPTION must come before all other statements" );
	} else if ( keyword.kind == TokenKind::Name ) {
		ParseInstruction( keyword.text );
	} else {
		FailUnexpected( "a statement" );
	}

	ExpectSymbol( ';' );
}

void idArbParser::ParseInstruction( std::string_view name ) {
	constexpr std::string_view SATURATE = "_SAT";

	std::string_view base = name;
	const bool       saturate =
		program.stage == Stage::Fragment && name.ends_with( SATURATE );

	if ( saturate ) {
		base.remove_suffix( SATURATE.size() );
	}

	const InstructionInfo *info = FindInstruction( base, program.stage );

	if ( !info || ( saturate && info->opcode == Opcode::Kil ) ) {
		Fail( std::format( "unknown instruction '{}'", name ) );
		return;
	}

	Take();

	Instruction instruction{ .opcode = info->opcode };

	// destination
	if ( info->opcode == Opcode::Arl ) {
		instruction.destination = ParseAddressDestination();
	} else if ( info->opcode != Opcode::Kil ) {
		instruction.destination = ParseDestination( saturate );
	}

	// sources
	if ( base == "SWZ" ) {
		ExpectSymbol( ',' );
		instruction.sources[0] = ParseSourceRegister();
		ParseExtendedSwizzle( instruction.sources[0] );
	} else {
		for ( int i = 0; i < SourceCount( info->opcode ); i++ ) {
			if ( info->opcode != Opcode::Kil ) {
				ExpectSymbol( ',' );
			}

			instruction.sources[i] = ParseSource( info->scalar );
		}
	}

	// texture
	if ( info->opcode == Opcode::Tex || info->opcode == Opcode::Txb
		|| info->opcode == Opcode::Txp ) {
		instruction.texture = ParseTexture();
	}

	program.instructions.push_back( instruction );
}

void idArbParser::ParseAttrib() {
	Take();
	const std::string_view name = ExpectName( "a name" );
	ExpectSymbol( '=' );
	Declare( name, ParseAttributeBinding() );
}

void idArbParser::ParseOutput() {
	Take();
	const std::string_view name = ExpectName( "a name" );
	ExpectSymbol( '=' );
	Declare( name, ParseResultBinding() );
}

void idArbParser::ParseAlias() {
	Take();
	const std::string_view name = ExpectName( "a name" );
	ExpectSymbol( '=' );

	if ( const Symbol *symbol = FindSymbol( ExpectName( "a name" ) ) ) {
		Declare( name, *symbol );
	}
}

void idArbParser::ParseParam() {
	Take();
	const std::string_view name = ExpectName( "a name" );

	if ( Peek().IsSymbol( '[' ) ) {
		ParseParamArray( name );
		return;
	}

	ExpectSymbol( '=' );
	Declare( name, ParseSingleParameter() );
}

void idArbParser::ParseParamArray( std::string_view name ) {
	std::optional<int> declaredSize;

	ExpectSymbol( '[' );

	if ( !Peek().IsSymbol( ']' ) ) {
		declaredSize = ExpectInteger( MAX_PROGRAM_PARAMETERS + 1 );
	}

	ExpectSymbol( ']' );
	ExpectSymbol( '=' );
	ExpectSymbol( '{' );

	ParameterArray array;

	do {
		const auto items = ParseParameterItem( true );
		array.elements.insert(
			array.elements.end(), items.begin(), items.end() );
	} while ( AcceptSymbol( ',' ) );

	ExpectSymbol( '}' );

	const int size = static_cast<int>( array.elements.size() );

	if ( size > MAX_PROGRAM_PARAMETERS ) {
		Fail( std::format( "array '{}' is too big", name ) );
	} else if ( declaredSize.value_or( size ) != size ) {
		Fail( std::format(
			"array '{}' has {} elements, not {}", name, size, *declaredSize ) );
	}

	arrays.push_back( std::move( array ) );
	Declare( name, ArrayIndex{ static_cast<int>( arrays.size() ) - 1 } );
}

void idArbParser::ParseTemp() {
	Take();

	do {
		const std::string_view name = ExpectName( "a name" );
		const int index = static_cast<int>( program.temporaries.size() );

		program.temporaries.emplace_back( name );
		Declare( name, Register{ RegisterFile::Temporary, index } );
	} while ( AcceptSymbol( ',' ) );
}

void idArbParser::ParseAddress() {
	Take();

	do {
		const std::string_view name = ExpectName( "a name" );
		const int              index = program.addressRegisters++;

		Declare( name, Register{ RegisterFile::Address, index } );
	} while ( AcceptSymbol( ',' ) );
}

void idArbParser::Declare( std::string_view name, Symbol symbol ) {
	constexpr std::string_view RESERVED[] = {
		"vertex",
		"fragment",
		"result",
		"program",
		"state",
		"texture",
	};

	if ( std::ranges::contains( RESERVED, name ) ) {
		Fail( std::format( "'{}' is a reserved word", name ) );
	} else if ( !symbols.try_emplace( name, std::move( symbol ) ).second ) {
		Fail( std::format( "'{}' is declared twice", name ) );
	}
}

/*
====================================================================

BINDINGS

====================================================================
*/

Register idArbParser::ParseAttributeBinding() {
	const bool             isVertex = program.stage == Stage::Vertex;
	const std::string_view prefix = isVertex ? "vertex" : "fragment";

	if ( !Peek().IsName( prefix ) ) {
		FailUnexpected( std::format( "a {} attribute", prefix ) );
		return {};
	}

	Take();
	return isVertex ? ParseVertexAttribute() : ParseFragmentAttribute();
}

Register idArbParser::ParseVertexAttribute() {
	const std::string_view name = ExpectMember( "an attribute" );

	if ( name == "position" ) {
		return AttributeRegister( SLOT_POSITION );
	}

	if ( name == "normal" ) {
		return AttributeRegister( SLOT_NORMAL );
	}

	if ( name == "color" ) {
		if ( AcceptMember( "secondary" ) ) {
			return AttributeRegister( SLOT_SECONDARY_COLOR );
		}

		AcceptMember( "primary" );
		return AttributeRegister( SLOT_PRIMARY_COLOR );
	}

	if ( name == "fogcoord" ) {
		return AttributeRegister( SLOT_FOGCOORD );
	}

	if ( name == "texcoord" ) {
		return AttributeRegister(
			SLOT_TEXCOORD0 + OptionalIndex( MAX_TEXCOORDS ) );
	}

	// the first four weights are all the engine could ever set
	if ( name == "weight" ) {
		OptionalIndex( 1 );
		return AttributeRegister( SLOT_WEIGHT );
	}

	if ( name == "attrib" ) {
		return AttributeRegister( ExpectIndex( MAX_ATTRIBUTES ) );
	}

	Fail( std::format( "vertex.{} is not supported", name ) );
	return {};
}

Register idArbParser::ParseFragmentAttribute() {
	const std::string_view name = ExpectMember( "an attribute" );

	if ( name == "color" ) {
		if ( AcceptMember( "secondary" ) ) {
			return VaryingRegister( Varying::SecondaryColor );
		}

		AcceptMember( "primary" );
		return VaryingRegister( Varying::PrimaryColor );
	}

	if ( name == "texcoord" ) {
		return VaryingRegister(
			Varying::TexCoord0, OptionalIndex( MAX_TEXCOORDS ) );
	}

	if ( name == "fogcoord" ) {
		return VaryingRegister( Varying::FogCoord );
	}

	if ( name == "position" ) {
		return { RegisterFile::Position };
	}

	Fail( std::format( "fragment.{} is not supported", name ) );
	return {};
}

Register idArbParser::ParseResultBinding() {
	if ( !Peek().IsName( "result" ) ) {
		FailUnexpected( "a result" );
		return {};
	}

	Take();
	return program.stage == Stage::Vertex ? ParseVertexResult()
										  : ParseFragmentResult();
}

Register idArbParser::ParseVertexResult() {
	const std::string_view name = ExpectMember( "a result" );

	if ( name == "position" ) {
		if ( positionInvariant ) {
			Fail( "a position invariant program can't write "
				  "result.position" );
		}

		return { RegisterFile::Position };
	}

	if ( name == "color" ) {
		return ParseVertexColorResult();
	}

	if ( name == "texcoord" ) {
		return VaryingRegister(
			Varying::TexCoord0, OptionalIndex( MAX_TEXCOORDS ) );
	}

	if ( name == "fogcoord" ) {
		return VaryingRegister( Varying::FogCoord );
	}

	if ( name == "pointsize" ) {
		return { RegisterFile::Discarded };
	}

	Fail( std::format( "result.{} is not supported", name ) );
	return {};
}

// Two-sided lighting is never on in the engine, so back colors are dropped.
Register idArbParser::ParseVertexColorResult() {
	const bool isBack = AcceptMember( "back" );

	if ( !isBack ) {
		AcceptMember( "front" );
	}

	const bool isSecondary = AcceptMember( "secondary" );

	if ( !isSecondary ) {
		AcceptMember( "primary" );
	}

	if ( isBack ) {
		return { RegisterFile::Discarded };
	}

	return VaryingRegister(
		isSecondary ? Varying::SecondaryColor : Varying::PrimaryColor );
}

Register idArbParser::ParseFragmentResult() {
	const std::string_view name = ExpectMember( "a result" );

	if ( name == "color" ) {
		return { RegisterFile::Color };
	}

	if ( name == "depth" ) {
		return { RegisterFile::Depth };
	}

	Fail( std::format( "result.{} is not supported", name ) );
	return {};
}

std::vector<Parameter> idArbParser::ParseParameterItem( bool allowRange ) {
	if ( Peek().IsName( "program" ) ) {
		return ParseProgramParameter( allowRange );
	}

	if ( Peek().IsName( "state" ) ) {
		return ParseStateParameter( allowRange );
	}

	if ( Peek().IsSymbol( '{' ) ) {
		return { ParseLiteralVector() };
	}

	// a lone scalar fills all components, unlike a vector of one
	const float value = ExpectSignedNumber();
	return { Parameter{ .value = { value, value, value, value } } };
}

std::vector<Parameter> idArbParser::ParseProgramParameter( bool allowRange ) {
	Take();

	const std::string_view name = ExpectMember( "env or local" );
	ParameterKind          kind = ParameterKind::Env;

	if ( name == "local" ) {
		kind = ParameterKind::Local;
	} else if ( name != "env" ) {
		Fail( std::format( "program.{} is not a parameter", name ) );
	}

	int first = 0;
	int last = 0;

	if ( allowRange ) {
		std::tie( first, last ) = ExpectIndexRange( MAX_PROGRAM_PARAMETERS );
	} else {
		first = last = ExpectIndex( MAX_PROGRAM_PARAMETERS );
	}

	std::vector<Parameter> parameters;

	for ( int i = first; i <= last; i++ ) {
		parameters.push_back( { .kind = kind, .index = i } );
	}

	return parameters;
}

std::vector<Parameter> idArbParser::ParseStateParameter( bool allowRange ) {
	Take();

	const std::string_view name = ExpectMember( "a state" );

	if ( name == "matrix" ) {
		return ParseMatrixRows( allowRange );
	}

	if ( name == "fog" ) {
		if ( AcceptMember( "color" ) ) {
			return { Parameter{ .kind = ParameterKind::FogColor } };
		}

		if ( AcceptMember( "params" ) ) {
			return { Parameter{ .kind = ParameterKind::FogParams } };
		}

		FailUnexpected( "color or params" );
		return {};
	}

	const bool isVertex = program.stage == Stage::Vertex;

	if ( !isVertex && name == "depth" && AcceptMember( "range" ) ) {
		return { Parameter{ .kind = ParameterKind::DepthRange } };
	}

	if ( isVertex && name == "clip" ) {
		const int index = ExpectIndex( MAX_CLIP_PLANES );

		if ( AcceptMember( "plane" ) ) {
			return { Parameter{
				.kind = ParameterKind::ClipPlane,
				.index = index,
			} };
		}
	}

	if ( !isVertex && name == "texenv" ) {
		const int index = OptionalIndex( MAX_TEXTURE_UNITS );

		if ( AcceptMember( "color" ) ) {
			return { Parameter{
				.kind = ParameterKind::TexEnvColor,
				.index = index,
			} };
		}
	}

	Fail( std::format( "state.{} is not supported", name ) );
	return {};
}

std::vector<Parameter> idArbParser::ParseMatrixRows( bool allowRange ) {
	const std::string_view name = ExpectMember( "a matrix" );
	Parameter              parameter{ .kind = ParameterKind::MatrixRow };

	if ( name == "modelview" ) {
		parameter.matrix = Matrix::ModelView;
		parameter.index = OptionalIndex( MAX_MATRICES );
	} else if ( name == "projection" ) {
		parameter.matrix = Matrix::Projection;
	} else if ( name == "mvp" ) {
		parameter.matrix = Matrix::ModelViewProjection;
	} else if ( name == "texture" ) {
		parameter.matrix = Matrix::Texture;
		parameter.index = OptionalIndex( MAX_TEXCOORDS );
	} else if ( name == "program" ) {
		parameter.matrix = Matrix::Program;
		parameter.index = ExpectIndex( MAX_MATRICES );
	} else {
		Fail( std::format( "state.matrix.{} is not supported", name ) );
	}

	if ( AcceptMember( "inverse" ) ) {
		parameter.form = MatrixForm::Inverse;
	} else if ( AcceptMember( "transpose" ) ) {
		parameter.form = MatrixForm::Transpose;
	} else if ( AcceptMember( "invtrans" ) ) {
		parameter.form = MatrixForm::InverseTranspose;
	}

	int first = 0;
	int last = 3;

	if ( AcceptMember( "row" ) ) {
		std::tie( first, last ) = ExpectIndexRange( 4 );
	}

	if ( !allowRange && first != last ) {
		Fail( "a whole matrix only fits in an array, select one row" );
	}

	std::vector<Parameter> rows;

	for ( int row = first; row <= last; row++ ) {
		parameter.row = row;
		rows.push_back( parameter );
	}

	return rows;
}

Parameter idArbParser::ParseSingleParameter() {
	const auto parameters = ParseParameterItem( false );
	return parameters.empty() ? Parameter{} : parameters.front();
}

// Missing components are ( 0, 0, 0, 1 ).
Parameter idArbParser::ParseLiteralVector() {
	std::array<float, 4> value = { 0.0f, 0.0f, 0.0f, 1.0f };
	std::size_t          count = 0;

	ExpectSymbol( '{' );

	do {
		if ( count == value.size() ) {
			Fail( "a vector has at most 4 components" );
			break;
		}

		value[count++] = ExpectSignedNumber();
	} while ( AcceptSymbol( ',' ) );

	ExpectSymbol( '}' );
	return { .value = value };
}

/*
====================================================================

OPERANDS

====================================================================
*/

Destination idArbParser::ParseDestination( bool saturate ) {
	Destination destination{ .saturate = saturate };

	if ( Peek().IsName( "result" ) ) {
		destination.reg = ParseResultBinding();
	} else {
		const std::string_view name = ExpectName( "a destination" );
		const Symbol          *symbol = FindSymbol( name );

		if ( !symbol ) {
			return destination;
		}

		const Register *reg = std::get_if<Register>( symbol );

		if ( !reg || !IsWritable( *reg, program.stage ) ) {
			Fail( std::format( "'{}' can't be written", name ) );
			return destination;
		}

		destination.reg = *reg;
	}

	destination.mask = ParseWriteMask();
	return destination;
}

Destination idArbParser::ParseAddressDestination() {
	const std::string_view name = ExpectName( "an address register" );
	const Symbol          *symbol = FindSymbol( name );

	if ( !symbol ) {
		return {};
	}

	const Register *reg = std::get_if<Register>( symbol );

	if ( !reg || reg->file != RegisterFile::Address ) {
		Fail( std::format( "'{}' is not an address register", name ) );
		return {};
	}

	if ( !AcceptMember( "x" ) ) {
		FailUnexpected( "'.x'" );
	}

	return { .reg = *reg, .mask = 0b0001 };
}

Source idArbParser::ParseSource( bool scalar ) {
	const bool negate = AcceptMinus();
	Source     source = ParseSourceRegister();

	source.swizzle = ParseSwizzle( scalar );
	source.negate = negate ? ALL_COMPONENTS : 0;
	return source;
}

Source idArbParser::ParseSourceRegister() {
	const Token &token = Peek();

	// implicit bindings
	if ( token.IsName( "vertex" ) || token.IsName( "fragment" ) ) {
		return { .reg = ParseAttributeBinding() };
	}

	if ( token.IsName( "program" ) || token.IsName( "state" )
		|| token.kind != TokenKind::Name ) {
		const Parameter parameter = ParseSingleParameter();
		return { .reg = Use( parameter ) };
	}

	// declared names
	const std::string_view name = Take().text;

	if ( name == "result" ) {
		Fail( "results can't be read" );
		return {};
	}

	const Symbol *symbol = FindSymbol( name );

	if ( !symbol ) {
		return {};
	}

	if ( const auto *array = std::get_if<ArrayIndex>( symbol ) ) {
		return ParseArrayElement( arrays[array->index] );
	}

	if ( const auto *parameter = std::get_if<Parameter>( symbol ) ) {
		return { .reg = Use( *parameter ) };
	}

	const Register reg = std::get<Register>( *symbol );

	if ( !IsReadable( reg, program.stage ) ) {
		Fail( std::format( "'{}' can't be read", name ) );
	}

	return { .reg = reg };
}

// array[3], array[A0.x], array[A0.x + 3] or array[A0.x - 3]
Source idArbParser::ParseArrayElement( ParameterArray &array ) {
	const int size = static_cast<int>( array.elements.size() );

	ExpectSymbol( '[' );

	if ( Peek().kind != TokenKind::Name ) {
		const int index = ExpectInteger( size );
		ExpectSymbol( ']' );
		return { .reg = Use( array.elements[index] ) };
	}

	const int addressRegister = ParseAddressDestination().reg.index;
	int       offset = 0;

	if ( AcceptSymbol( '+' ) ) {
		offset = ExpectInteger( MAX_ADDRESS_OFFSET );
	} else if ( AcceptSymbol( '-' ) ) {
		offset = -ExpectInteger( MAX_ADDRESS_OFFSET + 1 );
	}

	ExpectSymbol( ']' );

	return {
		.reg = { RegisterFile::Parameter, MakeAddressable( array ) + offset },
		.addressRegister = addressRegister,
	};
}

Swizzle idArbParser::ParseSwizzle( bool scalar ) {
	if ( !AcceptSymbol( '.' ) ) {
		if ( scalar ) {
			FailUnexpected( "a component, like '.x'" );
		}

		return IDENTITY_SWIZZLE;
	}

	const std::string_view suffix = Peek().text;
	const auto             components = FindComponents( suffix );
	const bool             validSize =
		suffix.size() == 1 || ( suffix.size() == 4 && !scalar );

	if ( !components || !validSize ) {
		FailUnexpected( scalar ? "one component" : "a swizzle" );
		return IDENTITY_SWIZZLE;
	}

	Take();

	Swizzle swizzle;

	for ( std::size_t i = 0; i < swizzle.size(); i++ ) {
		swizzle[i] = static_cast<Selector>(
			( *components )[suffix.size() == 1 ? 0 : i] );
	}

	return swizzle;
}

// Four times 0, 1 or a component, each with a sign.
void idArbParser::ParseExtendedSwizzle( Source &source ) {
	for ( int i = 0; i < 4; i++ ) {
		ExpectSymbol( ',' );

		if ( AcceptMinus() ) {
			source.negate |= 1 << i;
		}

		const Token token = Peek();

		if ( token.kind == TokenKind::Integer && token.text == "0" ) {
			source.swizzle[i] = Selector::Zero;
		} else if ( token.kind == TokenKind::Integer && token.text == "1" ) {
			source.swizzle[i] = Selector::One;
		} else if ( const auto component = FindComponent( token.text.front() );
			component && token.text.size() == 1 ) {
			source.swizzle[i] = static_cast<Selector>( component->index );
		} else {
			FailUnexpected( "0, 1 or a component" );
		}

		Take();
	}
}

// Components must be in order and can't repeat.
ComponentMask idArbParser::ParseWriteMask() {
	if ( !AcceptSymbol( '.' ) ) {
		return ALL_COMPONENTS;
	}

	const auto components = FindComponents( Peek().text );

	if ( !components || components->empty()
		|| !std::ranges::is_sorted( *components, std::less_equal{} ) ) {
		FailUnexpected( "a write mask" );
		return ALL_COMPONENTS;
	}

	Take();

	ComponentMask mask = 0;

	for ( const int component : *components ) {
		mask |= 1 << component;
	}

	return mask;
}

TextureUse idArbParser::ParseTexture() {
	TextureUse use;

	ExpectSymbol( ',' );

	if ( !Peek().IsName( "texture" ) ) {
		FailUnexpected( "a texture unit" );
	}

	Take();
	use.unit = OptionalIndex( MAX_TEXTURE_UNITS );
	ExpectSymbol( ',' );

	const std::string_view target = ExpectName( "a texture target" );

	if ( target == "1D" ) {
		use.target = TextureTarget::Tex1D;
	} else if ( target == "2D" ) {
		use.target = TextureTarget::Tex2D;
	} else if ( target == "3D" ) {
		use.target = TextureTarget::Tex3D;
	} else if ( target == "CUBE" ) {
		use.target = TextureTarget::Cube;
	} else if ( target == "RECT" ) {
		use.target = TextureTarget::Rect;
	} else {
		Fail( std::format( "texture target '{}' is not supported", target ) );
	}

	const auto known =
		std::ranges::find( program.textures, use.unit, &TextureUse::unit );

	if ( known == program.textures.end() ) {
		program.textures.push_back( use );
	} else if ( known->target != use.target ) {
		Fail( std::format( "texture[{}] is used with two targets", use.unit ) );
	}

	return use;
}

/*
====================================================================

PROGRAM CONTENTS

====================================================================
*/

const idArbParser::Symbol *idArbParser::FindSymbol( std::string_view name ) {
	const auto symbol = symbols.find( name );

	if ( symbol == symbols.end() ) {
		Fail( std::format( "'{}' is not declared", name ) );
		return nullptr;
	}

	return &symbol->second;
}

// Give a parameter a register on its first use, so unused ones cost nothing.
Register idArbParser::Use( const Parameter &parameter ) {
	const auto intern = []( auto &list, const auto &value, auto isSame ) {
		const auto found = std::ranges::find_if( list, isSame );
		const int  index = static_cast<int>( found - list.begin() );

		if ( found == list.end() ) {
			list.push_back( value );
		}

		return index;
	};

	if ( parameter.kind != ParameterKind::Literal ) {
		return { RegisterFile::Parameter,
			intern(
				program.parameters, parameter, [&]( const Parameter &other ) {
					return other == parameter;
				} ) };
	}

	// compare bits: 0 and -0 differ
	using Bits = std::array<std::uint32_t, 4>;
	const auto bits = std::bit_cast<Bits>( parameter.value );

	return { RegisterFile::Constant,
		intern( program.constants, parameter.value,
			[&]( const std::array<float, 4> &other ) {
				return std::bit_cast<Bits>( other ) == bits;
			} ) };
}

/*
Relative addressing needs the elements next to each other, so the array gets
its own run of slots. Literals go there too: one block to index, whatever the
array is made of.
*/
int idArbParser::MakeAddressable( ParameterArray &array ) {
	if ( !array.firstSlot ) {
		array.firstSlot = static_cast<int>( program.parameters.size() );
		program.parameters.insert( program.parameters.end(),
			array.elements.begin(), array.elements.end() );
	}

	return *array.firstSlot;
}

// Position invariance is the same four dot products a program would use.
void idArbParser::AppendPositionTransform() {
	for ( int row = 0; row < 4; row++ ) {
		program.instructions.push_back( {
			.opcode = Opcode::Dp4,
			.destination = {
				.reg = { RegisterFile::Position },
				.mask = static_cast<ComponentMask>( 1 << row ),
			},
			.sources = {
				Source { .reg = AttributeRegister( SLOT_POSITION ) },
				Source { .reg = Use(
					MatrixRow( Matrix::ModelViewProjection, row ) ) },
			},
		} );
	}
}

/*
Append the fog the way the spec writes it as instructions:

    linear	factor = ( end - fogcoord ) / ( end - start )
    exp		factor = e ^ -( density * fogcoord )
    exp2	factor = e ^ -( density * fogcoord ) ^ 2
*/
void idArbParser::AppendFog() {
	constexpr float LOG2_E = 1.44269504f;

	const Register factor = {
		RegisterFile::Temporary,
		static_cast<int>( program.temporaries.size() ),
	};
	const Register color = { RegisterFile::Color };
	const Source   fogCoord = {
		  .reg = VaryingRegister( Varying::FogCoord ),
		  .swizzle = Replicate( Selector::X ),
	};

	program.temporaries.emplace_back( "fogFactor" );

	const auto fogParam = [&]( Selector selector ) {
		return Source{
			.reg = Use( { .kind = ParameterKind::FogParams } ),
			.swizzle = Replicate( selector ),
		};
	};
	const auto append = [&]( Opcode opcode, Destination destination,
							std::array<Source, 3> sources ) {
		program.instructions.push_back( {
			.opcode = opcode,
			.destination = destination,
			.sources = sources,
		} );
	};

	const Source factorSource = { .reg = factor };

	if ( fog == Fog::Linear ) {
		append( Opcode::Sub, { .reg = factor },
			{ fogParam( Selector::Z ), fogCoord } );
		append( Opcode::Mul, { .reg = factor, .saturate = true },
			{ factorSource, fogParam( Selector::W ) } );
	} else {
		append( Opcode::Mul, { .reg = factor },
			{ fogParam( Selector::X ), fogCoord } );

		if ( fog == Fog::Exp2 ) {
			append( Opcode::Mul, { .reg = factor },
				{ factorSource, factorSource } );
		}

		const Register scale =
			Use( { .value = { -LOG2_E, -LOG2_E, -LOG2_E, -LOG2_E } } );

		append( Opcode::Mul, { .reg = factor },
			{ factorSource, Source{ .reg = scale } } );
		append( Opcode::Ex2, { .reg = factor, .saturate = true },
			{ factorSource } );
	}

	// fog applies to the clamped color and leaves alpha alone
	append( Opcode::Mov, { .reg = color, .saturate = true },
		{ Source{ .reg = color } } );
	append( Opcode::Lrp, { .reg = color, .mask = 0b0111 },
		{
			factorSource,
			Source{ .reg = color },
			Source{ .reg = Use( { .kind = ParameterKind::FogColor } ) },
		} );
}

} // namespace arb
