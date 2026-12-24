// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "EditGameCheck.h"
#include "EditSession.h"

/*
================
WithConditionParms
================
*/
std::vector<editParm_t> WithConditionParms( std::vector<editParm_t> parms ) {
	parms.append_range( std::vector<editParm_t>{
		{ .name = "entity",
			.help = "the name of an entity, or `player`. Without it the "
					"condition is about `game.state`" },
		{ .name = "property",
			.help = "a path into the JSON of `game.get`, or of `game.state`: "
					"`health`, `door.state`, `origin.z`, `script.AI_DEAD`, "
					"`player.weapon`" },
		{ .name = "equals",
			.help = "the property has this value",
			.type = EDIT_VALUE },
		{ .name = "min",
			.help = "the property is a number and not below this",
			.type = EDIT_NUMBER },
		{ .name = "max",
			.help = "the property is a number and not above this",
			.type = EDIT_NUMBER },
		{ .name = "near",
			.help = "the property, `origin` if none is named, is a place "
					"within `within` of this one",
			.type = EDIT_VECTOR },
		{ .name = "within",
			.help = "the distance for `near`",
			.type = EDIT_NUMBER,
			.defaultValue = 16 },
		{ .name = "exists",
			.help = "whether there is such an entity or property at all",
			.type = EDIT_BOOL },
	} );
	return parms;
}

/*
================
FindProperty
================
*/
const idJson *FindProperty( const idJson &json, std::string_view path ) {
	// a key of an entity may have a dot in it
	if ( const idJson *whole = json.IsObject() ? json.Find( path ) : nullptr ) {
		return whole;
	}

	const size_t      dot = path.find( '.' );
	const std::string first( path.substr( 0, dot ) );
	const idJson     *member = nullptr;

	if ( json.IsObject() ) {
		member = json.Find( first );
	} else if ( json.IsArray() ) {
		constexpr std::string_view axes = "xyz";
		const idJson::array_t     &elements = json.GetArray();

		size_t      index = first.size() == 1 ? axes.find( first ) : axes.npos;
		const char *end = first.data() + first.size();
		if ( index == axes.npos
			&& std::from_chars( first.data(), end, index ).ptr != end ) {
			return nullptr;
		}
		member = index < elements.size() ? &elements[index] : nullptr;
	}

	if ( !member || dot == path.npos ) {
		return member;
	}
	return FindProperty( *member, path.substr( dot + 1 ) );
}

/*
================
IsEqual

A command line has only text, there `5` is 5 and `true` is true
================
*/
static bool IsEqual( const idJson &value, const idJson &wanted ) {
	const auto text = []( const idJson &json ) {
		return json.IsString() ? json.GetUTF8() : json.Write();
	};

	return text( value ) == text( wanted );
}

/*
================
DistanceTo

Nothing if the value is no place
================
*/
static std::optional<float> DistanceTo(
	const idJson &value, const idVec3 &place ) {
	if ( !value.IsArray() || value.GetArray().size() != 3 ) {
		return std::nullopt;
	}

	idVec3 there;
	for ( int i = 0; i < 3; i++ ) {
		if ( !value.GetArray()[i].IsNumber() ) {
			return std::nullopt;
		}
		there[i] = value.GetArray()[i].GetNumber();
	}
	return ( there - place ).Length();
}

/*
================
MemberNames

For a hint, all of an object or of what a path leads to until it goes wrong
================
*/
static std::string MemberNames( const idJson &json, std::string_view path ) {
	const idJson *parent = &json;

	for ( size_t dot = path.rfind( '.' ); dot != path.npos;
		dot = path.substr( 0, dot ).rfind( '.' ) ) {
		if ( const idJson *found =
				 FindProperty( json, path.substr( 0, dot ) ) ) {
			parent = found;
			break;
		}
	}
	if ( !parent->IsObject() ) {
		return "it is " + parent->Write();
	}

	std::string names;
	for ( const auto &[name, member] : parent->GetObject() ) {
		names += ( names.empty() ? "there is " : ", " ) + name;
	}
	return names;
}

/*
================
CheckGame
================
*/
editResult_t<editFinding_t> CheckGame(
	idEditSession &session, const idEditParms &parms ) {
	const auto isGiven = [&]( const char *name ) { return parms.Has( name ); };

	const bool hasEntity = isGiven( "entity" );
	const bool isAboutValue = isGiven( "equals" ) || isGiven( "min" )
		|| isGiven( "max" ) || isGiven( "near" );
	if ( !isAboutValue && !isGiven( "exists" ) ) {
		return std::unexpected( editError_t{ .code = EDIT_INVALID_PARAMETER,
			.message = "the condition is missing",
			.hint = "`equals`, `min`, `max`, `near` or `exists` make one" } );
	}

	std::string property =
		isGiven( "property" ) ? parms.GetString( "property" ) : "";
	if ( property.empty() && isGiven( "near" ) ) {
		property = "origin";
	}
	if ( property.empty() && ( isAboutValue || !hasEntity ) ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			hasEntity ? "\"property\" is missing"
					  : "\"entity\" or \"property\" is missing" );
	}

	const std::string owner =
		hasEntity ? "\"" + parms.GetString( "entity" ) + "\"" : "the game";
	const std::string name =
		property.empty() ? owner : "\"" + property + "\" of " + owner;

	// is it there?
	idJson subject = idJson::Object();
	if ( hasEntity ) {
		subject.Set( "entity", parms.Get( "entity" ) );
	}
	const auto json =
		session.AskGame( hasEntity ? "game.get" : "game.state", subject );
	if ( !json
		&& ( json.error().code != EDIT_NOT_FOUND || !isGiven( "exists" ) ) ) {
		return std::unexpected( json.error() );
	}

	const idJson *value = !json ? nullptr
		: property.empty()      ? &*json
								: FindProperty( *json, property );
	if ( isGiven( "exists" )
		&& ( !value || !parms.GetBool( "exists" ) || !isAboutValue ) ) {
		return editFinding_t{ ( value != nullptr ) == parms.GetBool( "exists" ),
			name + ( value ? " exists" : " doesn't exist" ),
			value && !property.empty() ? *value : idJson() };
	}
	if ( !value ) {
		return std::unexpected( editError_t{ .code = EDIT_NOT_FOUND,
			.message = "there is no " + name,
			.hint = MemberNames( *json, property ) } );
	}

	// the first condition that doesn't hold is the finding
	const auto finding = [&]( bool holds, const std::string &wanted ) {
		return editFinding_t{ holds,
			name + " is " + value->Write() + ( holds ? "" : ", not " + wanted ),
			*value };
	};
	const auto isWrongType = [&]( const char *wanted ) {
		return EditFail( EDIT_INVALID_PARAMETER,
			name + " is " + value->Write() + ", which is no " + wanted );
	};

	if ( isGiven( "equals" ) && !IsEqual( *value, parms.Get( "equals" ) ) ) {
		return finding( false, parms.Get( "equals" ).Write() );
	}

	for ( const char *limit : { "min", "max" } ) {
		if ( !isGiven( limit ) ) {
			continue;
		}
		if ( !value->IsNumber() ) {
			return isWrongType( "number" );
		}

		const bool   isMin = std::string_view( limit ) == "min";
		const double bound = parms.GetNumber( limit );
		const double number = value->GetNumber();
		if ( isMin ? number < bound : number > bound ) {
			return finding( false,
				( isMin ? "at least " : "at most " )
					+ parms.Get( limit ).Write() );
		}
	}

	if ( isGiven( "near" ) ) {
		const auto distance = DistanceTo( *value, parms.GetVector( "near" ) );
		if ( !distance ) {
			return isWrongType( "place" );
		}
		if ( *distance > parms.GetNumber( "within" ) ) {
			return finding( false,
				"within " + parms.Get( "within" ).Write() + " of "
					+ parms.Get( "near" ).Write() + " but "
					+ idJson( *distance ).Write() + " away" );
		}
	}
	return finding( true, "" );
}
