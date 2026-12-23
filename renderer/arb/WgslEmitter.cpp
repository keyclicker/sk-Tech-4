// SPDX-License-Identifier: GPL-3.0-or-later

#include "WgslEmitter.h"

#include <algorithm>
#include <bit>
#include <iterator>

namespace arb {

namespace {

constexpr int VARYING_COUNT = std::to_underlying( Varying::Count );

struct Helper {
	Opcode				opcode;
	std::string_view	code;
};

/*
Instructions WGSL has no safe equivalent for.

As function calls they are never evaluated at compile time, where WGSL
turns a pole or an overflow into an error.
*/
constexpr std::string_view LIMITS =
R"(const maxFloat = 0x1.fffffep+127f;
const minNormal = 0x1p-126f;

)";

constexpr std::string_view POWER =
R"(// 0 to the power of 0 is 1.
fn arbPower( base: f32, exponent: f32 ) -> f32 {
	let magnitude = abs( base );
	let pole = select( 0.0, maxFloat, exponent < 0.0 );
	let power = select( pow( magnitude, exponent ), pole,
		magnitude < minNormal );

	return select( power, 1.0, exponent == 0.0 );
}

)";

constexpr Helper HELPERS[] = {
	{ Opcode::Rcp,
R"(fn arbReciprocal( x: f32 ) -> f32 {
	let pole = select( maxFloat, -maxFloat, x < 0.0 );

	return select( 1.0 / x, pole, abs( x ) < minNormal );
}

)" },
	{ Opcode::Rsq,
R"(fn arbReciprocalRoot( x: f32 ) -> f32 {
	let magnitude = abs( x );

	return select( inverseSqrt( magnitude ), maxFloat,
		magnitude < minNormal );
}

)" },
	{ Opcode::Lg2,
R"(fn arbLog2( x: f32 ) -> f32 {
	let magnitude = abs( x );

	return select( log2( magnitude ), -maxFloat, magnitude < minNormal );
}

)" },
	{ Opcode::Exp,
R"(fn arbExp( x: f32 ) -> vec4f {
	return vec4f( exp2( floor( x ) ), fract( x ), exp2( x ), 1.0 );
}

)" },
	{ Opcode::Log,
R"(// Take the exponent from the bits: log2 may round 2.99 up to 3.
fn arbLog( x: f32 ) -> vec4f {
	let magnitude = abs( x );
	let parts = frexp( magnitude );
	let result = vec4f( f32( parts.exp - 1 ), parts.fract * 2.0,
		log2( magnitude ), 1.0 );

	return select( result, vec4f( -maxFloat, 1.0, -maxFloat, 1.0 ),
		magnitude < minNormal );
}

)" },
	{ Opcode::Lit,
R"(fn arbLight( v: vec4f ) -> vec4f {
	let diffuse = max( v.x, 0.0 );
	let exponent = clamp( v.w, -127.9999, 127.9999 );
	let specular = select( 0.0, arbPower( max( v.y, 0.0 ), exponent ),
		v.x > 0.0 );

	return vec4f( 1.0, diffuse, specular, 1.0 );
}

)" },
};

// Name of a varying as a struct field and as a local variable.
std::string VaryingName( int varying ) {
	switch ( static_cast<Varying>( varying ) ) {
		case Varying::PrimaryColor:		return "primaryColor";
		case Varying::SecondaryColor:	return "secondaryColor";
		case Varying::FogCoord:			return "fogCoord";

		default:
			return std::format( "texCoord{}",
				varying - std::to_underlying( Varying::TexCoord0 ) );
	}
}

/*
The index makes the name unique. ARB allows $ in names, WGSL doesn't.
*/
std::string TemporaryName( std::string_view name, int index ) {
	std::string result = std::format( "t{}_{}", index, name );
	std::ranges::replace( result, '$', '_' );
	return result;
}

std::string_view TextureType( TextureTarget target ) {
	switch ( target ) {
		case TextureTarget::Tex1D:
		case TextureTarget::Tex2D:
		case TextureTarget::Rect:
			return "texture_2d<f32>";
		case TextureTarget::Tex3D:
			return "texture_3d<f32>";
		case TextureTarget::Cube:
			return "texture_cube<f32>";
	}

	return "";
}

}  // namespace

idWgslEmitter::idWgslEmitter( const Program &program, const Options &options,
		std::optional<SlotMask> consumed )
		: program( program ), options( options ) {
	shader.stage = program.stage;
	shader.parameters = program.parameters;
	shader.textures = program.textures;

	Analyze( consumed );
}

Shader idWgslEmitter::Emit() {
	EmitBindings();
	EmitHelpers();

	if ( IsVertex() ) {
		EmitVertexInterface();
		EmitVertexMain();
	} else {
		EmitFragmentInterface();
		EmitFragmentMain();
	}

	return std::move( shader );
}

/*
====================================================================

REFLECTION

====================================================================
*/

void idWgslEmitter::Analyze( std::optional<SlotMask> consumed ) {
	for ( const Instruction &i : program.instructions ) {
		for ( int s = 0; s < SourceCount( i.opcode ); s++ ) {
			AnalyzeRead( i.sources[s].reg );
		}

		if ( i.opcode == Opcode::Kil ) {
			shader.discards = true;
		} else {
			AnalyzeWrite( i.destination.reg );
		}
	}

	if ( IsVertex() ) {
		shader.varyings = consumed.value_or( writtenVaryings );
	}

	if ( readsPosition && options.flipFragmentPosition ) {
		targetSizeSlot = static_cast<int>( shader.parameters.size() );
		shader.parameters.push_back(
			{ .kind = ParameterKind::RenderTargetSize } );
	}
}

void idWgslEmitter::AnalyzeRead( const Register &reg ) {
	if ( reg.file == RegisterFile::Attribute ) {
		shader.attributes |= SlotBit( reg.index );
	} else if ( reg.file == RegisterFile::Varying ) {
		shader.varyings |= SlotBit( reg.index );
	} else if ( reg.file == RegisterFile::Position ) {
		readsPosition = true;
	}
}

void idWgslEmitter::AnalyzeWrite( const Register &reg ) {
	if ( reg.file == RegisterFile::Varying ) {
		writtenVaryings |= SlotBit( reg.index );
	} else if ( reg.file == RegisterFile::Depth ) {
		shader.writesDepth = true;
	}
}

/*
====================================================================

MODULE SCOPE

====================================================================
*/

void idWgslEmitter::EmitBindings() {
	const BindingLayout &layout = options.bindings;

	if ( !shader.parameters.empty() ) {
		for ( std::size_t i = 0; i < shader.parameters.size(); i++ ) {
			Line( "// {}: {}", i, Describe( shader.parameters[i] ) );
		}

		Line( "@group({}) @binding({})", layout.parameterGroup,
			IsVertex()
				? layout.vertexParameterBinding
				: layout.fragmentParameterBinding );
		Line( "var<uniform> parameters: array<vec4f, {}>;\n",
			shader.parameters.size() );
	}

	for ( const auto &[unit, target] : shader.textures ) {
		const int offset = unit * layout.unitStride;

		Line( "@group({}) @binding({}) var texture{}: {};",
			layout.textureGroup, layout.firstTextureBinding + offset,
			unit, TextureType( target ) );
		Line( "@group({}) @binding({}) var sampler{}: sampler;\n",
			layout.textureGroup, layout.firstSamplerBinding + offset, unit );
	}
}

// Declare only the helpers this program calls.
void idWgslEmitter::EmitHelpers() {
	const auto uses = [&]( Opcode opcode ) {
		return std::ranges::contains( program.instructions, opcode,
			&Instruction::opcode );
	};
	const bool usesPower = uses( Opcode::Pow ) || uses( Opcode::Lit );

	if ( usesPower
			|| std::ranges::any_of( HELPERS, uses, &Helper::opcode ) ) {
		shader.wgsl += LIMITS;
	}

	if ( usesPower ) {
		shader.wgsl += POWER;
	}

	for ( const Helper &helper : HELPERS ) {
		if ( uses( helper.opcode ) ) {
			shader.wgsl += helper.code;
		}
	}
}

void idWgslEmitter::EmitVertexInterface() {
	if ( shader.attributes ) {
		Line( "struct VertexInput {{" );

		for ( int slot = 0; slot < MAX_ATTRIBUTES; slot++ ) {
			if ( shader.attributes & SlotBit( slot ) ) {
				Line( "\t@location({0}) attrib{0}: vec4f,", slot );
			}
		}

		Line( "}}\n" );
	}

	Line( "struct VertexOutput {{" );
	Line( "\t@invariant @builtin(position) position: vec4f," );
	EmitVaryingFields();
	Line( "}}\n" );
}

void idWgslEmitter::EmitFragmentInterface() {
	if ( shader.varyings || readsPosition ) {
		Line( "struct FragmentInput {{" );

		if ( readsPosition ) {
			Line( "\t@builtin(position) position: vec4f," );
		}

		EmitVaryingFields();
		Line( "}}\n" );
	}

	Line( "struct FragmentOutput {{" );
	Line( "\t@location(0) color: vec4f," );

	if ( shader.writesDepth ) {
		Line( "\t@builtin(frag_depth) depth: f32," );
	}

	Line( "}}\n" );
}

void idWgslEmitter::EmitVaryingFields() {
	for ( int varying = 0; varying < VARYING_COUNT; varying++ ) {
		if ( shader.varyings & SlotBit( varying ) ) {
			Line( "\t@location({}) {}: vec4f,", varying,
				VaryingName( varying ) );
		}
	}
}

/*
====================================================================

FUNCTION SCOPE

====================================================================
*/

void idWgslEmitter::EmitVertexMain() {
	Line( "@vertex" );
	Line( "fn {}({}) -> VertexOutput {{", ENTRY_POINT,
		shader.attributes ? " input: VertexInput " : "" );

	// results
	Line( "\tvar position = vec4f( 0.0, 0.0, 0.0, 1.0 );" );

	for ( int varying = 0; varying < VARYING_COUNT; varying++ ) {
		if ( ( shader.varyings | writtenVaryings ) & SlotBit( varying ) ) {
			Line( "\tvar {} = vec4f( 0.0, 0.0, 0.0, 1.0 );",
				VaryingName( varying ) );
		}
	}

	EmitLocals();

	for ( const Instruction &i : program.instructions ) {
		EmitInstruction( i );
	}

	// epilogue
	Line( "\n\tvar output: VertexOutput;\n" );
	Line( "\toutput.position = position;" );

	if ( options.remapDepth ) {
		Line( "\toutput.position.z = ( position.z + position.w ) * 0.5;" );
	}

	if ( options.flipClipY ) {
		Line( "\toutput.position.y = -position.y;" );
	}

	for ( int varying = 0; varying < VARYING_COUNT; varying++ ) {
		if ( !( shader.varyings & SlotBit( varying ) ) ) {
			continue;
		}

		const std::string name = VaryingName( varying );

		// GL clamps vertex colors, and a fog coordinate is a scalar
		switch ( static_cast<Varying>( varying ) ) {
			case Varying::PrimaryColor:
			case Varying::SecondaryColor:
				Line( "\toutput.{0} = saturate( {0} );", name );
				break;
			case Varying::FogCoord:
				Line( "\toutput.{0} = vec4f( {0}.x, 0.0, 0.0, 1.0 );",
					name );
				break;
			default:
				Line( "\toutput.{0} = {0};", name );
				break;
		}
	}

	Line( "\n\treturn output;" );
	Line( "}}" );
}

void idWgslEmitter::EmitFragmentMain() {
	Line( "@fragment" );
	Line( "fn {}({}) -> FragmentOutput {{", ENTRY_POINT,
		shader.varyings || readsPosition ? " input: FragmentInput " : "" );

	// results
	Line( "\tvar color = vec4f( 0.0, 0.0, 0.0, 1.0 );" );

	if ( shader.writesDepth ) {
		Line( "\tvar depth = vec4f( 0.0, 0.0, 0.0, 1.0 );" );
	}

	// inputs
	if ( targetSizeSlot >= 0 ) {
		Line( "\tlet position = vec4f( input.position.x, "
			"parameters[{}].y - input.position.y,\n"
			"\t\tinput.position.zw );", targetSizeSlot );
	} else if ( readsPosition ) {
		Line( "\tlet position = input.position;" );
	}

	EmitLocals();

	for ( const Instruction &i : program.instructions ) {
		EmitInstruction( i );
	}

	// epilogue
	Line( "\n\tvar output: FragmentOutput;\n" );
	Line( "\toutput.color = color;" );

	if ( shader.writesDepth ) {
		Line( "\toutput.depth = saturate( depth.z );" );
	}

	Line( "\n\treturn output;" );
	Line( "}}" );
}

/*
Constants are let declarations on purpose: that makes everything computed
from them a runtime expression. In a constant expression an overflow or a
division by zero would fail to compile.
*/
void idWgslEmitter::EmitLocals() {
	for ( std::size_t i = 0; i < program.constants.size(); i++ ) {
		const auto &v = program.constants[i];
		Line( "\tlet c{} = vec4f( {}, {}, {}, {} );", i,
			v[0], v[1], v[2], v[3] );
	}

	for ( std::size_t i = 0; i < program.temporaries.size(); i++ ) {
		Line( "\tvar {}: vec4f;", TemporaryName( program.temporaries[i],
			static_cast<int>( i ) ) );
	}

	for ( int i = 0; i < program.addressRegisters; i++ ) {
		Line( "\tvar a{}: i32;", i );
	}

	Line( "" );
}

void idWgslEmitter::EmitInstruction( const Instruction &i ) {
	if ( i.opcode == Opcode::Kil ) {
		Line( "\tif any( {} < vec4f( 0.0 ) ) {{", Vector( i.sources[0] ) );
		Line( "\t\tdiscard;" );
		Line( "\t}}" );
	} else if ( i.opcode == Opcode::Arl ) {
		Line( "\t{} = i32( floor( {} ) );", Name( i.destination.reg ),
			Component( i.sources[0], 0 ) );
	} else if ( i.destination.reg.file != RegisterFile::Discarded ) {
		EmitWrite( i.destination, Compute( i ) );
	}
}

/*
WGSL can't assign to several components at once, so a partial write selects
between the new and the old value. The value is complete before anything is
stored, thus an instruction may read its own destination.
*/
void idWgslEmitter::EmitWrite( const Destination &destination,
		const Value &value ) {
	const std::string target = Name( destination.reg );
	const ComponentMask mask = destination.mask;

	std::string text = destination.saturate
		? std::format( "saturate( {} )", value.text )
		: value.text;

	if ( std::has_single_bit( mask ) ) {
		const char component = "xyzw"[std::countr_zero( mask )];

		if ( value.scalar ) {
			Line( "\t{}.{} = {};", target, component, text );
		} else {
			Line( "\t{0}.{1} = ( {2} ).{1};", target, component, text );
		}

		return;
	}

	if ( value.scalar ) {
		text = std::format( "vec4f( {} )", text );
	}

	if ( mask == ALL_COMPONENTS ) {
		Line( "\t{} = {};", target, text );
		return;
	}

	Line( "\t{0} = select( {0}, {1},\n"
		"\t\tvec4<bool>( {2}, {3}, {4}, {5} ) );", target, text,
		( mask & 1 ) != 0, ( mask & 2 ) != 0,
		( mask & 4 ) != 0, ( mask & 8 ) != 0 );
}

/*
====================================================================

EXPRESSIONS

====================================================================
*/

idWgslEmitter::Value idWgslEmitter::Compute( const Instruction &i ) const {
	const auto &[a, b, c] = i.sources;

	const auto scalarCall = [&]( std::string_view function ) {
		return Value { std::format( "{}( {} )", function,
			Component( a, 0 ) ), true };
	};
	const auto vectorCall = [&]( std::string_view function ) {
		return Value { std::format( "{}( {} )", function, Vector( a ) ) };
	};
	const auto binaryCall = [&]( std::string_view function ) {
		return Value { std::format( "{}( {}, {} )", function,
			Vector( a ), Vector( b ) ) };
	};
	const auto infix = [&]( char op ) {
		return Value { std::format( "{} {} {}", Vector( a ), op,
			Vector( b ) ) };
	};

	switch ( i.opcode ) {
		// component by component
		case Opcode::Abs:	return vectorCall( "abs" );
		case Opcode::Flr:	return vectorCall( "floor" );
		case Opcode::Frc:	return vectorCall( "fract" );
		case Opcode::Mov:	return { Vector( a ) };
		case Opcode::Add:	return infix( '+' );
		case Opcode::Sub:	return infix( '-' );
		case Opcode::Mul:	return infix( '*' );
		case Opcode::Max:	return binaryCall( "max" );
		case Opcode::Min:	return binaryCall( "min" );
		case Opcode::Mad:
			return { std::format( "{} * {} + {}",
				Vector( a ), Vector( b ), Vector( c ) ) };
		case Opcode::Sge:
			return { std::format( "vec4f( {} >= {} )",
				Vector( a ), Vector( b ) ) };
		case Opcode::Slt:
			return { std::format( "vec4f( {} < {} )",
				Vector( a ), Vector( b ) ) };
		case Opcode::Cmp:
			return { std::format( "select( {}, {}, {} < vec4f( 0.0 ) )",
				Vector( c ), Vector( b ), Vector( a ) ) };
		case Opcode::Lrp:
			return { std::format( "mix( {}, {}, {} )",
				Vector( c ), Vector( b ), Vector( a ) ) };

		// one result in every component
		case Opcode::Dp3:
			return { std::format( "dot( {}, {} )", Xyz( a ), Xyz( b ) ),
				true };
		case Opcode::Dp4:
			return { std::format( "dot( {}, {} )",
				Vector( a ), Vector( b ) ), true };
		case Opcode::Dph:
			return { std::format( "dot( {}, {} ) + {}",
				Xyz( a ), Xyz( b ), Component( b, 3 ) ), true };
		case Opcode::Pow:
			return { std::format( "arbPower( {}, {} )",
				Component( a, 0 ), Component( b, 0 ) ), true };
		case Opcode::Cos:	return scalarCall( "cos" );
		case Opcode::Sin:	return scalarCall( "sin" );
		case Opcode::Ex2:	return scalarCall( "exp2" );
		case Opcode::Lg2:	return scalarCall( "arbLog2" );
		case Opcode::Rcp:	return scalarCall( "arbReciprocal" );
		case Opcode::Rsq:	return scalarCall( "arbReciprocalRoot" );

		// each component its own way
		case Opcode::Lit:	return vectorCall( "arbLight" );
		case Opcode::Exp:
			return { std::format( "arbExp( {} )", Component( a, 0 ) ) };
		case Opcode::Log:
			return { std::format( "arbLog( {} )", Component( a, 0 ) ) };
		case Opcode::Dst:
			return { std::format( "vec4f( 1.0, {} * {}, {}, {} )",
				Component( a, 1 ), Component( b, 1 ),
				Component( a, 2 ), Component( b, 3 ) ) };
		case Opcode::Scs:
			return { std::format( "vec4f( cos( {0} ), sin( {0} ), 0.0, 1.0 )",
				Component( a, 0 ) ) };
		case Opcode::Xpd:
			return { std::format( "vec4f( cross( {}, {} ), 1.0 )",
				Xyz( a ), Xyz( b ) ) };

		case Opcode::Tex:
		case Opcode::Txb:
		case Opcode::Txp:
			return { Sample( i ) };

		// no value, see EmitInstruction
		case Opcode::Arl:
		case Opcode::Kil:
			break;
	}

	std::unreachable();
}

std::string idWgslEmitter::Sample( const Instruction &i ) const {
	const Source &source = i.sources[0];
	const auto [unit, target] = i.texture;

	const bool isFlat = target != TextureTarget::Tex3D
		&& target != TextureTarget::Cube;

	const std::string divide = i.opcode == Opcode::Txp
		? " / " + Component( source, 3 )
		: "";

	std::string coord = target == TextureTarget::Tex1D
		? std::format( "vec2f( {}{}, 0.5 )", Component( source, 0 ), divide )
		: Vector( source ) + ( isFlat ? ".xy" : ".xyz" ) + divide;

	if ( target == TextureTarget::Rect ) {
		coord += std::format( " / vec2f( textureDimensions( texture{} ) )",
			unit );
	}

	if ( i.opcode == Opcode::Txb ) {
		return std::format( "textureSampleBias( texture{0}, sampler{0}, "
			"{1}, {2} )", unit, coord, Component( source, 3 ) );
	}

	return std::format( "textureSample( texture{0}, sampler{0}, {1} )",
		unit, coord );
}

std::string idWgslEmitter::Name( const Register &reg ) const {
	switch ( reg.file ) {
		case RegisterFile::Temporary:
			return TemporaryName( program.temporaries[reg.index],
				reg.index );
		case RegisterFile::Address:
			return std::format( "a{}", reg.index );
		case RegisterFile::Attribute:
			return std::format( "input.attrib{}", reg.index );
		case RegisterFile::Varying:
			return ( IsVertex() ? "" : "input." )
				+ VaryingName( reg.index );
		case RegisterFile::Position:
			return "position";
		case RegisterFile::Color:
			return "color";
		case RegisterFile::Depth:
			return "depth";
		case RegisterFile::Parameter:
			return std::format( "parameters[{}]", reg.index );
		case RegisterFile::Constant:
			return std::format( "c{}", reg.index );
		case RegisterFile::Discarded:
			break;
	}

	std::unreachable();
}

// The register of a source, without swizzle and sign.
std::string idWgslEmitter::Read( const Source &source ) const {
	if ( source.addressRegister < 0 ) {
		return Name( source.reg );
	}

	return std::format( "parameters[a{} + {}]", source.addressRegister,
		source.reg.index );
}

std::string idWgslEmitter::Vector( const Source &source ) const {
	const bool isPlain = std::ranges::none_of( source.swizzle,
		[]( Selector selector ) { return selector >= Selector::Zero; } );
	const bool isUniformSign =
		source.negate == 0 || source.negate == ALL_COMPONENTS;

	if ( !isPlain || !isUniformSign ) {
		return std::format( "vec4f( {}, {}, {}, {} )",
			Component( source, 0 ), Component( source, 1 ),
			Component( source, 2 ), Component( source, 3 ) );
	}

	std::string text = Read( source );

	if ( source.swizzle != IDENTITY_SWIZZLE ) {
		text += '.';

		for ( const Selector selector : source.swizzle ) {
			text += "xyzw"[std::to_underlying( selector )];
		}
	}

	return source.negate ? std::format( "( -{} )", text ) : text;
}

std::string idWgslEmitter::Xyz( const Source &source ) const {
	return Vector( source ) + ".xyz";
}

std::string idWgslEmitter::Component( const Source &source,
		int component ) const {
	const Selector selector = source.swizzle[component];
	std::string text;

	if ( selector == Selector::Zero ) {
		text = "0.0";
	} else if ( selector == Selector::One ) {
		text = "1.0";
	} else {
		text = std::format( "{}.{}", Read( source ),
			"xyzw"[std::to_underlying( selector )] );
	}

	const bool negate = source.negate & ( 1 << component );

	return negate ? std::format( "( -{} )", text ) : text;
}

}  // namespace arb
