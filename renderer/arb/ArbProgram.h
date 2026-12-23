// SPDX-License-Identifier: GPL-3.0-or-later
//
// The representation between the parser and the emitter: a flat list of
// instructions with every name resolved to a register.

#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "ArbTranslator.h"

namespace arb {

// SWZ is not here: every source has an extended swizzle, so it is a Mov.
enum class Opcode {
	Abs,
	Add,
	Arl,
	Cmp,
	Cos,
	Dp3,
	Dp4,
	Dph,
	Dst,
	Ex2,
	Exp,
	Flr,
	Frc,
	Kil,
	Lg2,
	Lit,
	Log,
	Lrp,
	Mad,
	Max,
	Min,
	Mov,
	Mul,
	Pow,
	Rcp,
	Rsq,
	Scs,
	Sge,
	Sin,
	Slt,
	Sub,
	Tex,
	Txb,
	Txp,
	Xpd
};

enum class RegisterFile {
	Temporary,
	Address,
	Attribute, // vertex input, by generic slot
	Varying,   // vertex output or fragment input, by Varying
	Position,  // result.position or fragment.position
	Color,     // result.color of a fragment program
	Depth,     // result.depth
	Discarded, // results WebGPU has no use for
	Parameter, // Program::parameters
	Constant   // Program::constants
};

struct Register {
	RegisterFile file = RegisterFile::Temporary;
	int          index = 0;

	bool operator==( const Register & ) const = default;
};

enum class Selector : std::uint8_t {
	X,
	Y,
	Z,
	W,
	Zero,
	One
};

using Swizzle = std::array<Selector, 4>;

inline constexpr Swizzle IDENTITY_SWIZZLE = {
	Selector::X,
	Selector::Y,
	Selector::Z,
	Selector::W,
};

// bit n is component n
using ComponentMask = std::uint8_t;

inline constexpr ComponentMask ALL_COMPONENTS = 0b1111;

struct Source {
	Register      reg{};
	int           addressRegister = -1; // added to reg.index if set
	Swizzle       swizzle = IDENTITY_SWIZZLE;
	ComponentMask negate = 0;
};

struct Destination {
	Register      reg{};
	ComponentMask mask = ALL_COMPONENTS;
	bool          saturate = false;
};

struct Instruction {
	Opcode                opcode = Opcode::Mov;
	Destination           destination{}; // unused by Kil
	std::array<Source, 3> sources{};
	TextureUse            texture{}; // Tex, Txb and Txp only
};

struct Program {
	Stage                             stage = Stage::Vertex;
	std::vector<std::string>          temporaries;
	int                               addressRegisters = 0;
	std::vector<Parameter>            parameters;
	std::vector<std::array<float, 4>> constants;
	std::vector<Instruction>          instructions;
	std::vector<TextureUse>           textures; // by unit
};

// Number of operands an instruction reads.
constexpr int SourceCount( Opcode opcode ) {
	switch ( opcode ) {
		case Opcode::Cmp:
		case Opcode::Lrp:
		case Opcode::Mad: return 3;

		case Opcode::Add:
		case Opcode::Dp3:
		case Opcode::Dp4:
		case Opcode::Dph:
		case Opcode::Dst:
		case Opcode::Max:
		case Opcode::Min:
		case Opcode::Mul:
		case Opcode::Pow:
		case Opcode::Sge:
		case Opcode::Slt:
		case Opcode::Sub:
		case Opcode::Xpd: return 2;

		default: return 1;
	}
}

} // namespace arb
