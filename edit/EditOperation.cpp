// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditOperation.h"

/*
==============================================================================

    Types of parameters

==============================================================================
*/

/*
================
TypeText

For a message: "has to be ..."
================
*/
static std::string TypeText( const editParm_t &parm, editParmType_t type ) {
	switch ( type ) {
		case EDIT_STRING: return "a string";
		case EDIT_PATH: return "a path";
		case EDIT_NUMBER: return "a number";
		case EDIT_INTEGER: return "a whole number";
		case EDIT_BOOL: return "true or false";
		case EDIT_VECTOR: return "three numbers";
		case EDIT_VALUE: return "a string, a number, true or false";
		case EDIT_LIST: return "a list";
		case EDIT_KEYS: return "an object";
		case EDIT_ENUM: break;
	}

	std::string text = "one of";
	const char *separator = " ";
	for ( const char *value : parm.values ) {
		text += std::string( separator ) + "\"" + value + "\"";
		separator = ", ";
	}
	return text;
}

/*
================
IsOfType
================
*/
static bool IsOfType(
	const editParm_t &parm, editParmType_t type, const idJson &value ) {
	switch ( type ) {
		case EDIT_STRING:
		case EDIT_PATH: return value.IsString();
		case EDIT_NUMBER: return value.IsNumber();
		case EDIT_BOOL: return value.IsBool();
		case EDIT_LIST: return value.IsArray();
		case EDIT_KEYS: return value.IsObject();

		case EDIT_VALUE:
			return value.IsString() || value.IsNumber() || value.IsBool();

		case EDIT_INTEGER:
			return value.IsNumber()
				&& value.GetNumber() == std::trunc( value.GetNumber() )
				&& std::fabs( value.GetNumber() )
				<= std::numeric_limits<int>::max();

		case EDIT_VECTOR:
			return value.IsArray() && value.GetArray().size() == 3
				&& std::ranges::all_of( value.GetArray(), &idJson::IsNumber );

		case EDIT_ENUM:
			return value.IsString()
				&& std::ranges::contains( parm.values, value.GetUTF8(),
					[]( const char *name ) { return std::string( name ); } );
	}
	return false;
}

/*
================
CheckValue

What is wrong with a value, empty if nothing is
================
*/
static std::string CheckValue(
	const editParm_t &parm, editParmType_t type, const idJson &value ) {
	if ( !IsOfType( parm, type, value ) ) {
		// a wrong string says more than its type
		const bool        isHalf = type == EDIT_INTEGER && value.IsNumber();
		const std::string found =
			value.IsString() || isHalf ? value.Write() : value.TypeName();
		return "has to be " + TypeText( parm, type ) + ", not " + found;
	}

	if ( value.IsString() && value.GetUTF8().contains( '\0' ) ) {
		return "has a character 0 in it";
	}
	if ( type == EDIT_STRING && !value.GetText() ) {
		return "has a character that is not in Latin-1, which is all that the "
			   "engine knows";
	}

	if ( type == EDIT_LIST ) {
		for ( const idJson &element : value.GetArray() ) {
			const std::string wrong =
				CheckValue( parm, parm.elements, element );
			if ( !wrong.empty() ) {
				return "has an element that " + wrong;
			}
		}
	}

	if ( type == EDIT_KEYS ) {
		for ( const auto &[key, text] : value.GetObject() ) {
			std::string wrong = CheckValue( parm, EDIT_STRING, text );
			if ( wrong.empty() ) {
				wrong =
					CheckValue( parm, EDIT_STRING, idJson::FromUTF8( key ) );
			}
			if ( !wrong.empty() ) {
				return ( "has a key \"" + key + "\" that " ).append( wrong );
			}
		}
	}
	return "";
}

/*
================
TypeSchema
================
*/
static idJson TypeSchema( const editParm_t &parm, editParmType_t type ) {
	switch ( type ) {
		case EDIT_STRING: return idJson::Object( { { "type", "string" } } );
		case EDIT_NUMBER: return idJson::Object( { { "type", "number" } } );
		case EDIT_INTEGER: return idJson::Object( { { "type", "integer" } } );
		case EDIT_BOOL: return idJson::Object( { { "type", "boolean" } } );

		case EDIT_PATH:
			return idJson::Object(
				{ { "type", "string" }, { "format", "path" } } );

		case EDIT_VECTOR:
			return idJson::Object( {
				{ "type", "array" },
				{ "items", idJson::Object( { { "type", "number" } } ) },
				{ "minItems", 3 },
				{ "maxItems", 3 },
			} );

		case EDIT_VALUE:
			return idJson::Object( {
				{ "type", idJson::Array( { "string", "number", "boolean" } ) },
			} );

		case EDIT_LIST:
			return idJson::Object( {
				{ "type", "array" },
				{ "items", TypeSchema( parm, parm.elements ) },
			} );

		case EDIT_KEYS:
			return idJson::Object( {
				{ "type", "object" },
				{ "additionalProperties",
					idJson::Object( { { "type", "string" } } ) },
			} );

		case EDIT_ENUM: break;
	}

	idJson values = idJson::Array();
	for ( const char *value : parm.values ) {
		values.Append( value );
	}
	return idJson::Object( { { "type", "string" }, { "enum", values } } );
}

/*
==============================================================================

    idEditParms

==============================================================================
*/

const idJson &idEditParms::Get( std::string_view name ) const {
	const idJson *parm = parms.Find( name );

	if ( !parm ) {
		throw std::out_of_range( "no parameter " + std::string( name ) );
	}
	return *parm;
}

std::string idEditParms::GetString( std::string_view name ) const {
	return Get( name ).GetText().value();
}

std::filesystem::path idEditParms::GetPath( std::string_view name ) const {
	return Get( name ).GetUTF8();
}

double idEditParms::GetNumber( std::string_view name ) const {
	return Get( name ).GetNumber();
}

int idEditParms::GetInteger( std::string_view name ) const {
	return static_cast<int>( Get( name ).GetNumber() );
}

bool idEditParms::GetBool( std::string_view name ) const {
	return Get( name ).GetBool();
}

static idVec3 ToVector( const idJson &json ) {
	const idJson::array_t &numbers = json.GetArray();

	return idVec3( static_cast<float>( numbers[0].GetNumber() ),
		static_cast<float>( numbers[1].GetNumber() ),
		static_cast<float>( numbers[2].GetNumber() ) );
}

idVec3 idEditParms::GetVector( std::string_view name ) const {
	return ToVector( Get( name ) );
}

editKeys_t idEditParms::GetKeys( std::string_view name ) const {
	editKeys_t keys;

	for ( const auto &[key, value] : Get( name ).GetObject() ) {
		keys.emplace_back(
			*idJson::FromUTF8( key ).GetText(), value.GetText().value() );
	}
	return keys;
}

std::vector<std::string> idEditParms::GetStrings(
	std::string_view name ) const {
	std::vector<std::string> strings;

	for ( const idJson &element : Get( name ).GetArray() ) {
		strings.push_back( element.GetText().value() );
	}
	return strings;
}

std::vector<double> idEditParms::GetNumbers( std::string_view name ) const {
	std::vector<double> numbers;

	for ( const idJson &element : Get( name ).GetArray() ) {
		numbers.push_back( element.GetNumber() );
	}
	return numbers;
}

std::vector<int> idEditParms::GetIntegers( std::string_view name ) const {
	std::vector<int> numbers;

	for ( const idJson &element : Get( name ).GetArray() ) {
		numbers.push_back( static_cast<int>( element.GetNumber() ) );
	}
	return numbers;
}

std::vector<idVec3> idEditParms::GetVectors( std::string_view name ) const {
	std::vector<idVec3> vectors;

	for ( const idJson &element : Get( name ).GetArray() ) {
		vectors.push_back( ToVector( element ) );
	}
	return vectors;
}

/*
==============================================================================

    idEditOperation

==============================================================================
*/

const editParm_t *idEditOperation::FindParm( std::string_view name ) const {
	for ( const editParm_t &parm : parms ) {
		if ( name == parm.name ) {
			return &parm;
		}
	}
	return nullptr;
}

/*
================
idEditOperation::Check
================
*/
std::expected<idEditParms, editError_t> idEditOperation::Check(
	const idJson &given ) const {
	const auto invalid = []( std::string message, std::string hint = "" ) {
		return std::unexpected( editError_t{ .code = EDIT_INVALID_PARAMETER,
			.message = std::move( message ),
			.hint = std::move( hint ) } );
	};

	if ( !given.IsObject() ) {
		return invalid( "the parameters have to be an object" );
	}

	// a name that isn't known is a typing mistake, not something to ignore
	for ( const auto &[parmName, value] : given.GetObject() ) {
		if ( FindParm( parmName ) ) {
			continue;
		}

		std::string known;
		for ( const editParm_t &parm : parms ) {
			known += known.empty() ? "" : ", ";
			known += parm.name;
		}
		return invalid(
			std::string( name ) + " has no parameter \"" + parmName + "\"",
			known.empty() ? "it takes none" : "it takes " + known );
	}

	idJson checked = idJson::Object();

	for ( const editParm_t &parm : parms ) {
		const idJson *value = given.Find( parm.name );

		if ( value ) {
			const std::string wrong = CheckValue( parm, parm.type, *value );
			if ( !wrong.empty() ) {
				return invalid(
					std::string( "\"" ) + parm.name + "\" " + wrong );
			}
			checked.Set( parm.name, *value );
		} else if ( parm.required ) {
			return invalid( std::string( "\"" ) + parm.name + "\" is missing",
				std::string( parm.name ) + ": " + parm.help );
		} else if ( !parm.defaultValue.IsNull() ) {
			checked.Set( parm.name, parm.defaultValue );
		}
	}
	return idEditParms( std::move( checked ) );
}

/*
================
idEditOperation::Describe
================
*/
idJson idEditOperation::Describe() const {
	const char *needsNames[] = { "nothing", "files", "decls" };

	idJson properties = idJson::Object();
	idJson required = idJson::Array();
	idJson positional = idJson::Array();

	for ( const editParm_t &parm : parms ) {
		idJson schema = TypeSchema( parm, parm.type );

		schema.Set( "description", parm.help );
		if ( !parm.defaultValue.IsNull() ) {
			schema.Set( "default", parm.defaultValue );
		}
		properties.Set( parm.name, std::move( schema ) );

		if ( parm.required ) {
			required.Append( parm.name );
		}
		if ( parm.positional ) {
			positional.Append( parm.name );
		}
	}

	return idJson::Object( {
		{ "name", name },
		{ "help", help },
		{ "needs", needsNames[needs] },
		{ "changes", changes },
		{ "positional", positional },
		{ "parameters",
			idJson::Object( {
				{ "type", "object" },
				{ "properties", properties },
				{ "required", required },
				{ "additionalProperties", false },
			} ) },
	} );
}

/*
==============================================================================

    idEditOperationTable

==============================================================================
*/

void idEditOperationTable::Add( idEditOperation operation ) {
	assert( !Find( operation.name ) );
	operations.push_back( std::move( operation ) );
}

const idEditOperation *idEditOperationTable::Find(
	std::string_view name ) const {
	for ( const idEditOperation &operation : operations ) {
		if ( name == operation.name ) {
			return &operation;
		}
	}
	return nullptr;
}
