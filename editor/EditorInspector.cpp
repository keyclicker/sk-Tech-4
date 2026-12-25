// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "../edit/EditMapQuery.h"
#include "../edit/EditReferences.h"
#include "EditorInspector.h"

/*
==============================================================================

    Reading

==============================================================================
*/

static std::string Member( const idJson &json, std::string_view name ) {
	const idJson *member = json.Find( name );
	return member && member->IsString() ? member->GetUTF8() : std::string();
}

/*
================
idEditorInspector::Class

An unknown class has no keys, the problems of the map tell of it
================
*/
const idEditorInspector::class_t &idEditorInspector::Class(
	const std::string &name ) {
	const auto [found, isNew] = classes.try_emplace( name );
	class_t &read = found->second;
	if ( !isNew ) {
		return read;
	}

	const editAnswer_t answer = session.Run( "class.show",
		idJson::Object( { { "name", idJson::FromUTF8( name ) } } ) );
	if ( !answer.result ) {
		return read;
	}
	read.usage = Member( *answer.result, "usage" );
	for ( const idJson &key : answer.result->Find( "keys" )->GetArray() ) {
		if ( Member( key, "key" ) == "spawnclass" ) {
			continue; // of the code, not of a level
		}
		read.keys.push_back( { .key = Member( key, "key" ),
			.type = Member( key, "type" ),
			.help = Member( key, "help" ),
			.value = Member( key, "value" ),
			.from = Member( key, "from" ) } );
	}
	return read;
}

/*
================
idEditorInspector::ReadEntities

Of several entities the keys that all of them have
================
*/
void idEditorInspector::ReadEntities(
	const idEditMap &map, const std::vector<int> &ids ) {
	bool isFirst = true;

	for ( const int id : ids ) {
		const int index = map.IndexOf( id );
		if ( index == -1 ) {
			continue;
		}
		entities.push_back( map.Address( index ) );

		const std::string itsClass = Latin1ToUTF8( map.ClassName( index ) );
		if ( isFirst ) {
			className = itsClass;
			for ( const auto &[key, value] : map.Keys( index ) ) {
				own.push_back( { .known = { .key = Latin1ToUTF8( key ) },
					.value = Latin1ToUTF8( value ) } );
			}
			isFirst = false;
			continue;
		}

		if ( className != itsClass ) {
			className.clear();
		}
		std::erase_if( own, [&]( field_t &field ) {
			const std::string key =
				UTF8ToLatin1( field.known.key ).value_or( "" );
			field.isMixed |=
				Latin1ToUTF8( map.Value( index, key ) ) != field.value;
			return !map.HasKey( index, key );
		} );
	}

	title = entities.size() == 1
		? Latin1ToUTF8( entities[0] )
		: std::to_string( entities.size() ) + " entities";
	if ( className.empty() ) {
		return;
	}

	const class_t &known = Class( className );
	usage = known.usage;
	for ( const classKey_t &key : known.keys ) {
		const auto set =
			std::ranges::find_if( own, [&]( const field_t &field ) {
				return EditText_Equal( field.known.key, key.key );
			} );
		if ( set == own.end() ) {
			inherited.push_back( { .known = key, .value = key.value } );
		} else {
			const std::string spelled = set->known.key;
			set->known = key;
			set->known.key = spelled;
		}
	}
}

void idEditorInspector::ReadBrushes(
	const idEditMap &map, const std::vector<int> &indexes ) {
	const auto numPatches = std::ranges::count_if(
		indexes, [&]( int index ) { return map.IsPatch( 0, index ); } );
	const auto numBrushes =
		static_cast<std::ptrdiff_t>( indexes.size() ) - numPatches;

	const auto count = []( std::ptrdiff_t num, const char *one,
						   const char *many ) {
		return num == 0 ? std::string()
			: num == 1  ? std::string( one )
						: std::to_string( num ) + many;
	};
	brushes = count( numBrushes, "a brush", " brushes" );
	const std::string patches = count( numPatches, "a patch", " patches" );
	brushes += brushes.empty() || patches.empty() ? "" : " and ";
	brushes += patches;
	brushes += " of the world";

	for ( const int index : indexes ) {
		for ( const std::string &name : EditMap_Materials( map, 0, index ) ) {
			const std::string material = Latin1ToUTF8( name );
			if ( !std::ranges::contains( materials, material ) ) {
				materials.push_back( material );
			}
		}
	}
	std::ranges::sort( materials );
}

void idEditorInspector::ReadFaces(
	const idEditorLevel &level, const idEditorSelection &selection ) {
	brushes = EditorSurfaces( level, selection ).Name();

	for ( const editorItem_t &item : selection.Items() ) {
		const auto face = level.Face( item );
		if ( !face ) {
			continue;
		}
		const std::string material =
			Latin1ToUTF8( level.Geometry().Material( face->surface.material ) );
		if ( !std::ranges::contains( materials, material ) ) {
			materials.push_back( material );
		}
	}
}

// what it names, and what names it
void idEditorInspector::ReadLinks( const idEditMap &map, int entity ) {
	const auto add = [&]( const std::string &key, int other,
						 std::string_view way ) {
		links.push_back( { Latin1ToUTF8( key ) + std::string( way )
				+ Latin1ToUTF8( map.Address( other ) ),
			{ map.IdOf( other ) } } );
	};

	for ( const auto &[key, value] : map.Keys( entity ) ) {
		if ( EditKey_IsReference( key ) && !value.empty() ) {
			for ( const int target : map.Find( value ) ) {
				add( key, target, " → " );
			}
		}
	}
	for ( const editMention_t &mention :
		EditMap_FindReferences( map, map.NameOf( entity ) ) ) {
		add( mention.key, mention.entity, " ← " );
	}
}

void idEditorInspector::Read(
	const idEditorLevel &level, const idEditorSelection &selection ) {
	levelRevision = level.Revision();
	selectionRevision = selection.Revision();
	title.clear();
	className.clear();
	usage.clear();
	entities.clear();
	own.clear();
	inherited.clear();
	links.clear();
	brushes.clear();
	materials.clear();

	subject = EditorSubject( level, selection );
	for ( int i = 0; i < 3 && !subject.IsEmpty(); i++ ) {
		position[i] = subject.reference[i];
		size[i] = subject.bounds[1][i] - subject.bounds[0][i];
	}

	const idEditMap       &map = level.Map();
	const std::vector<int> ids = selection.Entities();
	const std::vector<int> indexes = selection.Primitives();
	if ( !ids.empty() ) {
		ReadEntities( map, ids );
	}
	if ( ids.size() == 1 ) {
		ReadLinks( map, map.IndexOf( ids[0] ) );
	}
	if ( !indexes.empty() ) {
		ReadBrushes( map, indexes );
	}
	if ( selection.HasFaces() ) {
		ReadFaces( level, selection );
	}
}

/*
==============================================================================

    Changing

==============================================================================
*/

static editCall_t EntityCall( const char *name, const idEditorLevel &level,
	const std::string &entity, const char *parm, idJson value ) {
	return { name,
		idJson::Object( {
			{ "map", level.Path() },
			{ "entity", entity },
			{ parm, std::move( value ) },
		} ) };
}

void idEditorInspector::SetKey(
	const std::string &key, const std::string &value ) {
	idJson keys = idJson::Object();
	keys.Set( key, idJson::FromUTF8( value ) );

	std::vector<editCall_t> calls;
	calls.reserve( entities.size() );
	for ( const std::string &entity : entities ) {
		calls.push_back(
			EntityCall( "entity.set", *shown, entity, "keys", keys ) );
	}
	change( "Set " + key, std::move( calls ) );
}

void idEditorInspector::RemoveKey( const std::string &key ) {
	std::vector<editCall_t> calls;
	calls.reserve( entities.size() );
	for ( const std::string &entity : entities ) {
		calls.push_back( EntityCall( "entity.unset", *shown, entity, "keys",
			idJson::Array( { idJson::FromUTF8( key ) } ) ) );
	}
	change( "Remove " + key, std::move( calls ) );
}

/*
==============================================================================

    Describing

==============================================================================
*/

static kitColor_t ParseColor( const std::string &text ) {
	idVec3 color( 1.0f, 1.0f, 1.0f );
	sscanf( text.c_str(), "%f %f %f", &color.x, &color.y, &color.z );

	const auto part = []( float value ) {
		return static_cast<uint8_t>(
			std::clamp( value, 0.0f, 1.0f ) * 255.0f + 0.5f );
	};
	return { part( color.x ), part( color.y ), part( color.z ), 255 };
}

static std::string ColorText( kitColor_t color ) {
	return va( "%.3g %.3g %.3g", color.r / 255.0f, color.g / 255.0f,
		color.b / 255.0f );
}

/*
================
idEditorInspector::DescribeField

An inherited value is a hint in an empty field: it is there, but not here
================
*/
void idEditorInspector::DescribeField(
	idKit &ui, field_t &field, bool isOwn, const offer_t &offerOf ) {
	const classKey_t &known = field.known;
	const std::string tip = known.help
		+ ( isOwn || known.from.empty() ? ""
										: ( known.help.empty() ? "" : "\n" )
					+ ( "from " + known.from ) );

	const idKitItem    row = KitProperty( ui, known.key );
	const kitOptions_t options = {
		.key = known.key, .tip = ui.Keep( tip ), .width = KitGrow()
	};

	const bool isYesOrNo =
		field.value.empty() || field.value == "0" || field.value == "1";
	if ( known.type == "bool" && isYesOrNo && !field.isMixed ) {
		bool isOn = atoi( field.value.c_str() ) != 0;
		if ( KitCheckbox( ui, known.key, isOn, options ) ) {
			SetKey( known.key, isOn ? "1" : "0" );
		}
	} else if ( ( known.type == "color" || known.key == "_color" ) && isOwn
		&& !field.isMixed ) {
		kitColor_t      color = ParseColor( field.value );
		const kitEdit_t edit = KitSwatch( ui, known.key, color, options );
		if ( edit != KIT_EDIT_NONE ) {
			field.value = ColorText( color );
		}
		if ( edit == KIT_EDIT_DONE ) {
			SetKey( known.key, field.value );
		}
	} else {
		std::string      text = isOwn && !field.isMixed ? field.value : "";
		std::string_view hint = field.isMixed ? "different values"
			: !isOwn                          ? std::string_view( field.value )
											  : std::string_view();
		if ( KitTextField( ui, known.key, text,
				 { .hint = hint, .leaves = true }, options )
			== KIT_EDIT_DONE ) {
			SetKey( known.key, text );
		}
	}

	const auto offer = offerOf( known.key, known.type );
	if ( offer && ( *offer != field.value || field.isMixed ) ) {
		const std::string label = "Take asset for " + known.key;
		if ( KitIconButton( ui, ui.Keep( label ), kitIcon_t::PLUS,
				 { .tip = ui.Keep(
					   "Take " + *offer + " from the asset browser" ) } ) ) {
			SetKey( known.key, *offer );
		}
	}
	if ( isOwn && known.key != "classname" && known.key != "name" ) {
		const std::string label = "Remove " + known.key;
		if ( KitIconButton( ui, ui.Keep( label ), kitIcon_t::CLOSE,
				 { .tip = known.from.empty()
						 ? "Remove the key"
						 : "Take the value of the class" } ) ) {
			RemoveKey( known.key );
		}
	}
}

void idEditorInspector::DescribeNewKey( idKit &ui ) {
	const idKitItem row =
		ui.Row( { .width = KitGrow(), .gap = ui.Theme().gap } );
	KitTextField( ui, "New key", newKey, { .hint = "key" },
		{ .width = KitGrow( 0.7f ) } );
	KitTextField( ui, "New value", newValue,
		{ .hint = "value", .leaves = true }, { .width = KitGrow() } );
	if ( KitButton(
			 ui, "Add", { .key = "Add key", .disabled = newKey.empty() } ) ) {
		SetKey( newKey, newValue );
		newKey.clear();
		newValue.clear();
	}
}

// three numbers in a row. The axis that has got another one, or -1
static int DescribeVector(
	idKit &ui, std::string_view label, double *values, double smallest ) {
	constexpr std::string_view AXES[] = { "X", "Y", "Z" };

	const idKitItem row = KitProperty( ui, label );
	int             done = -1;
	for ( int i = 0; i < 3; i++ ) {
		if ( KitNumber( ui, AXES[i], values[i],
				 { .min = smallest,
					 .step = 1.0,
					 .decimals = 3,
					 .isShort = true },
				 { .width = KitGrow() } )
			== KIT_EDIT_DONE ) {
			done = i;
		}
	}
	return done;
}

/*
================
idEditorInspector::DescribePlace

The place is the origin of one entity, and the lowest corner of anything else.
That corner stays when the size changes
================
*/
void idEditorInspector::DescribePlace( idKit &ui ) {
	const idKitSection section( ui, "Place" );
	if ( !section ) {
		return;
	}

	if ( const int axis = DescribeVector( ui, "Position", position, -1e30 );
		axis != -1 ) {
		idVec3 by = vec3_origin;
		by[axis] =
			static_cast<float>( position[axis] ) - subject.reference[axis];
		change( "Move " + subject.Name(),
			subject.Calls( "move", idJson::Object( { { "by", by } } ) ) );
	}
	if ( !subject.hasSize || subject.isLight ) {
		return; // a light has a key for it
	}
	if ( const int axis = DescribeVector( ui, "Size", size, 0.001 );
		axis != -1 ) {
		const float before = subject.bounds[1][axis] - subject.bounds[0][axis];
		if ( before <= 0.0f ) {
			return;
		}
		idVec3 factors( 1.0f, 1.0f, 1.0f );
		factors[axis] = static_cast<float>( size[axis] ) / before;
		change( "Size of " + subject.Name(),
			subject.Calls( "scale",
				idJson::Object( { { "factors", factors },
					{ "about", subject.bounds[0] } } ) ) );
	}
}

std::optional<editorItem_t> idEditorInspector::DescribeLinks( idKit &ui ) {
	std::optional<editorItem_t> chosen;
	for ( const link_t &link : links ) {
		if ( KitButton( ui, link.text, { .width = KitGrow() } ) ) {
			chosen = link.item;
		}
	}
	return chosen;
}

std::optional<editorItem_t> idEditorInspector::Describe( idKit &ui,
	const idEditorLevel &level, const idEditorSelection &selection,
	idEditorTexture &texture, idEditorPatch &patch, const offer_t &offerOf ) {
	if ( levelRevision != level.Revision()
		|| selectionRevision != selection.Revision() ) {
		Read( level, selection );
	}
	shown = &level;

	const kitTheme_t &theme = ui.Theme();
	const idKitItem   page =
		ui.Column( { .width = KitGrow(), .height = KitGrow() } );
	page->look = kitLook_t::PANEL;

	if ( selection.IsEmpty() ) {
		const idKitItem place = ui.Column(
			{ .width = KitGrow(), .padding = KitEdges( theme.padding ) } );
		KitParagraph( ui,
			"Nothing is selected. Click on something in a view or in the "
			"outliner.",
			{ .tone = kitTone_t::MUTED } );
		return std::nullopt;
	}

	// what is typed belongs to what it was typed for
	const std::string key = va( "%d", selection.Active().id );
	const idKitItem   whole = ui.Open( kitRole_t::GROUP, "", ui.Keep( key ) );
	whole->layout = {
		.axis = kitAxis_t::Y, .width = KitGrow(), .height = KitGrow()
	};

	const idKitScrollArea       scroll( ui, "Keys",
			  { .width = KitGrow(),
				  .height = KitGrow(),
				  .padding = KitEdges( theme.padding ),
				  .gap = theme.gap } );
	std::optional<editorItem_t> chosen;

	if ( !entities.empty() ) {
		KitHeading( ui, title );
		KitLabel( ui, className.empty() ? "several classes" : className,
			{ .key = "Class", .tone = kitTone_t::MUTED } );
		if ( !usage.empty() ) {
			KitParagraph( ui, usage, { .tone = kitTone_t::MUTED } );
		}
		DescribePlace( ui );
		if ( const idKitSection section( ui, "Set here" ); section ) {
			for ( field_t &field : own ) {
				DescribeField( ui, field, true, offerOf );
			}
			DescribeNewKey( ui );
		}
		if ( !inherited.empty() ) {
			if ( const idKitSection section( ui, "From the class" ); section ) {
				for ( field_t &field : inherited ) {
					DescribeField( ui, field, false, offerOf );
				}
			}
		}
		if ( !links.empty() ) {
			if ( const idKitSection section( ui, "Connections" ); section ) {
				chosen = DescribeLinks( ui );
			}
		}
	}
	if ( !brushes.empty() ) {
		KitHeading( ui, brushes );
		if ( entities.empty() && !subject.IsEmpty() ) {
			DescribePlace( ui );
		}
		if ( const idKitSection section( ui, "Materials" ); section ) {
			for ( const std::string &material : materials ) {
				KitLabel( ui, material );
			}
		}
		patch.Describe( ui );
		texture.Describe( ui );
	}
	return chosen;
}
