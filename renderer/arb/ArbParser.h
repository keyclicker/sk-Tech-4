// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <expected>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include "ArbLexer.h"
#include "ArbProgram.h"

namespace arb {

/*
Recursive descent over the grammar of the two ARB specs.

The first error is kept and moves the cursor to the End token, where every
rule fails or finishes. So rules don't have to check for errors, and what
they return after one is never seen.
*/
class idArbParser {
public:
								// tokens must end with an End token
								idArbParser( std::vector<Token> tokens,
									Stage stage );

	std::expected<Program, Error> Parse();

private:
	struct ParameterArray {
		std::vector<Parameter>	elements;

		// first slot of the contiguous copy, made for relative addressing
		std::optional<int>		firstSlot;
	};

	struct ArrayIndex {
		int						index = 0;
	};

	// what a declared name stands for
	using Symbol = std::variant<Register, Parameter, ArrayIndex>;

	enum class Fog {
		None,
		Linear,
		Exp,
		Exp2
	};

	std::vector<Token>			tokens;
	std::size_t					cursor = 0;
	std::optional<Error>		error;

	Program						program;
	std::map<std::string_view, Symbol> symbols;
	std::vector<ParameterArray>	arrays;

	bool						positionInvariant = false;
	bool						precisionHint = false;
	Fog							fog = Fog::None;

	// tokens
	const Token &				Peek() const { return tokens[cursor]; }
	Token						Take();
	bool						AcceptSymbol( char symbol );
	bool						AcceptMember( std::string_view name );
	void						ExpectSymbol( char symbol );
	std::string_view			ExpectName( std::string_view what );
	std::string_view			ExpectMember( std::string_view what );
	int							ExpectInteger( int limit );
	int							ExpectIndex( int limit );
	int							OptionalIndex( int limit );
	std::pair<int, int>			ExpectIndexRange( int limit );
	float						ExpectNumber();
	float						ExpectSignedNumber();
	bool						AcceptMinus();

	void						Fail( std::string message );
	void						FailUnexpected( std::string_view expected );

	// statements
	void						ParseOption();
	void						ParseStatement();
	void						ParseInstruction( std::string_view name );
	void						ParseAttrib();
	void						ParseOutput();
	void						ParseAlias();
	void						ParseParam();
	void						ParseParamArray( std::string_view name );
	void						ParseTemp();
	void						ParseAddress();
	void						Declare( std::string_view name,
									Symbol symbol );

	// bindings
	Register					ParseAttributeBinding();
	Register					ParseVertexAttribute();
	Register					ParseFragmentAttribute();
	Register					ParseResultBinding();
	Register					ParseVertexResult();
	Register					ParseVertexColorResult();
	Register					ParseFragmentResult();

	// Several rows or indices are only allowed in array initializers.
	std::vector<Parameter>		ParseParameterItem( bool allowRange );
	std::vector<Parameter>		ParseProgramParameter( bool allowRange );
	std::vector<Parameter>		ParseStateParameter( bool allowRange );
	std::vector<Parameter>		ParseMatrixRows( bool allowRange );
	Parameter					ParseSingleParameter();
	Parameter					ParseLiteralVector();

	// operands
	Destination					ParseDestination( bool saturate );
	Destination					ParseAddressDestination();
	Source						ParseSource( bool scalar );
	Source						ParseSourceRegister();
	Source						ParseArrayElement( ParameterArray &array );
	Swizzle						ParseSwizzle( bool scalar );
	void						ParseExtendedSwizzle( Source &source );
	ComponentMask				ParseWriteMask();
	TextureUse					ParseTexture();

	// program contents
	const Symbol *				FindSymbol( std::string_view name );
	Register					Use( const Parameter &parameter );
	int							MakeAddressable( ParameterArray &array );
	void						AppendPositionTransform();
	void						AppendFog();
};

}  // namespace arb
