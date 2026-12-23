// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <format>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ArbProgram.h"
#include "ArbTranslator.h"

namespace arb {

/*
Writes a parsed program as one WGSL module. This can't fail: whatever the
parser accepts has a translation.

The code is a straight line, with KIL as the only condition. So derivatives
are always uniform and the module validates with all diagnostics on.
*/
class idWgslEmitter {
public:
							// The program must outlive the emitter.
							idWgslEmitter( const Program &program,
								const Options &options,
								std::optional<SlotMask> consumed
									= std::nullopt );

	Shader					Emit();

private:
	// An expression and whether it is an f32 instead of a vec4f.
	struct Value {
		std::string			text;
		bool				scalar = false;
	};

	const Program &			program;
	const Options &			options;

	Shader					shader;
	SlotMask				writtenVaryings = 0;
	bool					readsPosition = false;
	int						targetSizeSlot = -1;

	bool					IsVertex() const {
		return program.stage == Stage::Vertex;
	}

	template<typename... Args>
	void					Line( std::format_string<Args...> format,
								Args &&... args ) {
		std::format_to( std::back_inserter( shader.wgsl ), format,
			std::forward<Args>( args )... );
		shader.wgsl += '\n';
	}

	// reflection
	void					Analyze( std::optional<SlotMask> consumed );
	void					AnalyzeRead( const Register &reg );
	void					AnalyzeWrite( const Register &reg );

	// module scope
	void					EmitBindings();
	void					EmitHelpers();
	void					EmitVertexInterface();
	void					EmitFragmentInterface();
	void					EmitVaryingFields();

	// function scope
	void					EmitLocals();
	void					EmitInstruction( const Instruction &i );
	void					EmitWrite( const Destination &destination,
								const Value &value );
	void					EmitVertexMain();
	void					EmitFragmentMain();

	// expressions
	Value					Compute( const Instruction &i ) const;
	std::string				Sample( const Instruction &i ) const;
	std::string				Name( const Register &reg ) const;
	std::string				Read( const Source &source ) const;
	std::string				Vector( const Source &source ) const;
	std::string				Xyz( const Source &source ) const;
	std::string				Component( const Source &source,
								int component ) const;
};

}  // namespace arb
