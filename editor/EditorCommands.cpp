// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>

#include "../edit/EditMapQuery.h"
#include "Editor.h"

/*
==============================================================================

    What the user can do with the level

    Each is one step of the history, made of the operations that sk4 has too.

==============================================================================
*/

// the steps that are not undone, which are the first of all
static int NumDone( const idEditHistory &history ) {
	return static_cast<int>(
		std::ranges::count( history.Steps(), false, &editStep_t::undone ) );
}

std::optional<idJson> idEditor::Do(
	const std::string &step, const std::vector<editCall_t> &calls ) {
	const editAnswer_t answer = session.RunAll( step, calls );
	if ( !answer.result ) {
		Fail( answer.result.error() );
		return std::nullopt;
	}
	level->Follow( selection );
	Say( step );
	return *answer.result->Find( "results" );
}

void idEditor::Undo( bool isRedo ) {
	idEditHistory &history = session.History();
	const auto     find = [&]() -> std::string {
        std::string name;
        for ( const editStep_t &step : history.Steps() ) {
            if ( step.undone ) {
                return isRedo ? step.name : name;
            }
            name = step.name;
        }
        return isRedo ? "" : name;
	};
	const std::string name = find();

	const editResult_t<void> done = isRedo ? history.Redo() : history.Undo();
	if ( !done ) {
		Fail( done.error() );
		return;
	}
	Say( ( isRedo ? "Again: " : "Undone: " ) + name );
}

void idEditor::GoTo( int step ) {
	while ( NumDone( session.History() ) > step + 1 ) {
		if ( !session.History().Undo() ) {
			return;
		}
	}
	while ( NumDone( session.History() ) < step + 1 ) {
		if ( !session.History().Redo() ) {
			return;
		}
	}
}

/*
================
idEditor::DescribeHistory

What was done, the last at the top. A click goes back to it, or forth again
================
*/
void idEditor::DescribeHistory( idKit &ui ) {
	const idKitItem page = ui.Column( { .width = KitGrow(),
		.height = KitGrow(),
		.padding = KitEdges( ui.Theme().gap ) } );
	page->look = kitLook_t::PANEL;

	const std::vector<editStep_t> &steps = session.History().Steps();
	const int                      num = static_cast<int>( steps.size() );
	const int                      done = NumDone( session.History() );

	const kitListEvent_t event =
		KitList( ui, "Steps", num + 1, [&]( int row, idKitItem &item ) {
			const int index = num - 1 - row;
			item->text = index < 0 ? "As it was opened"
								   : std::string_view( steps[index].name );
			item->Set( KIT_SELECTED, index == done - 1 );
			item->tone = index >= done ? kitTone_t::MUTED : kitTone_t::NORMAL;
			if ( index == savedSteps - 1 ) {
				KitLabel( ui, "saved", { .tone = kitTone_t::MUTED } );
			}
		} );
	if ( event.type == kitListEvent_t::CHOOSE
		|| event.type == kitListEvent_t::OPEN ) {
		soon.emplace_back(
			[this, step = num - 1 - event.row] { GoTo( step ); } );
	}
}

void idEditor::Save() {
	const editAnswer_t answer = session.Save();
	if ( !answer.result ) {
		Fail( answer.result.error() );
		return;
	}
	savedSteps = NumDone( session.History() );
	unsavedRevision = -1;
	if ( const auto removed = recovery->Write(); !removed ) {
		Fail( removed.error() ); // the next start would offer the copies
		return;
	}
	Say( answer.result->Find( "files" )->GetArray().empty()
			? "There is nothing to save"
			: "Saved " + level->Path() );
}

/*
==============================================================================

    Selecting

==============================================================================
*/

void idEditor::Select( std::vector<editorItem_t> items ) {
	soon.emplace_back(
		[this, items = std::move( items )] { selection.Set( items ); } );
}

void idEditor::SelectMore( const idJson &results ) {
	const idEditMap          &map = level->Map();
	std::vector<editorItem_t> items;

	const auto add = [&]( const idJson &made ) {
		const auto entity =
			map.Resolve( made.Find( "entity" )->GetText().value_or( "" ) );
		if ( !entity ) {
			return;
		}
		const idJson *brush = made.Find( "brush" );
		if ( !brush ) {
			brush = made.Find( "patch" );
		}
		items.push_back( *entity == 0 && brush
				? editorItem_t{ map.IdOf( 0 ),
					  static_cast<int>( brush->GetNumber() ) }
				: editorItem_t{ map.IdOf( *entity ) } );
	};

	for ( const idJson &result : results.GetArray() ) {
		bool isList = false;
		for ( const char *name : { "entities", "brushes", "patches" } ) {
			const idJson *list = result.Find( name );
			if ( list && list->IsArray() ) {
				std::ranges::for_each( list->GetArray(), add );
				isList = true;
			}
		}
		if ( !isList && result.Find( "entity" ) ) {
			add( result );
		}
	}
	selection.Add( items );
}

void idEditor::SelectNew( const idJson &results ) {
	selection.Clear();
	SelectMore( results );
}

void idEditor::LookAtSelection() {
	constexpr float SMALLEST = 64.0f; // or a lamp fills the view

	idBounds bounds = level->Bounds( selection );
	if ( bounds.IsCleared() ) {
		return;
	}
	bounds.AddBounds( idBounds( bounds.GetCenter() ).Expand( SMALLEST ) );

	for ( auto &[area, viewport] : viewports ) {
		viewport.camera.Frame( bounds );
	}
}

/*
================
idEditor::ShowSelection

A flat view that doesn't have it goes there. No other moves, and none gets
another size
================
*/
void idEditor::ShowSelection() {
	const idBounds bounds = level->Bounds( selection );
	if ( bounds.IsCleared() ) {
		return;
	}
	for ( auto &[area, viewport] : viewports ) {
		idEditorCamera &camera = viewport.camera;
		if ( !camera.IsFlat() ) {
			continue;
		}
		const kitRect_t view = { 0.0f, 0.0f, camera.Width(), camera.Height() };
		const auto      at = camera.Project( bounds.GetCenter() );
		if ( at && !view.Contains( *at ) ) {
			camera.SetOrigin( bounds.GetCenter() );
		}
	}
}

/*
==============================================================================

    Changing what is selected

==============================================================================
*/

// for what a face or a point can't do
void idEditor::AskForWhole() {
	if ( tool.HasPoints() ) {
		Say( "Points can only be moved. Esc lets go of them" );
	} else if ( selection.HasFaces() ) {
		Say( "That needs whole brushes, not faces: the menu selects them" );
	}
}

void idEditor::Delete() {
	const editorSubject_t subject = EditorSubject( *level, selection );
	if ( subject.IsEmpty() || tool.HasPoints() ) {
		AskForWhole();
		return;
	}
	Do( "Delete " + subject.Name(),
		subject.Calls( "delete", idJson::Object() ) );
}

// Beside the old ones, or nobody sees that there are two
void idEditor::Duplicate() {
	const editorSubject_t subject = EditorSubject( *level, selection );
	if ( subject.IsEmpty() ) {
		AskForWhole();
		return;
	}
	const idVec3 by( grid.size, -grid.size, 0.0f );
	if ( const auto copies = Do( "Duplicate " + subject.Name(),
			 subject.Calls(
				 "duplicate", idJson::Object( { { "by", by } } ) ) ) ) {
		SelectNew( *copies );
	}
}

/*
================
idEditor::Nudge

By the grid, along the screen of the view that was used last. The arrows move
the texture of a face
================
*/
void idEditor::Nudge( int right, int up, int deep ) {
	if ( selection.HasFaces() && !tool.HasPoints() ) {
		if ( deep == 0 ) {
			MoveTexture( right, up );
		}
		return;
	}
	const editorSubject_t subject = EditorSubject( *level, selection );
	const auto            viewport = viewports.find( lastArea );
	const bool            isNothing = subject.IsEmpty() && !tool.HasPoints();
	if ( isNothing || viewport == viewports.end() ) {
		return;
	}

	// the axis of the world that is the closest to one of the view
	const auto nearest = []( idVec3 vector, bool isLevel ) {
		if ( isLevel ) {
			vector.z = 0.0f;
		}
		int longest = 0;
		for ( int i = 1; i < 3; i++ ) {
			if ( idMath::Fabs( vector[i] ) > idMath::Fabs( vector[longest] ) ) {
				longest = i;
			}
		}
		idVec3 axis = vec3_origin;
		axis[longest] = vector[longest] < 0.0f ? -1.0f : 1.0f;
		return axis;
	};
	const idEditorCamera &camera = viewport->second.camera;
	const idMat3          axis = camera.Axis();
	const bool            isFlat = camera.IsFlat();

	const idVec3 toRight = nearest( -axis[1], !isFlat );
	const idVec3 toTop =
		isFlat ? nearest( axis[2], false ) : nearest( axis[0] + axis[2], true );
	const idVec3 toDeep =
		isFlat ? nearest( -axis[0], false ) : idVec3( 0.0f, 0.0f, 1.0f );
	const idVec3 by = ( toRight * static_cast<float>( right )
						  + toTop * static_cast<float>( up )
						  + toDeep * static_cast<float>( deep ) )
		* grid.size;

	if ( tool.HasPoints() ) {
		MovePoints( by );
		return;
	}
	Do( va( "Move %s by %g %g %g", subject.Name().c_str(), by.x, by.y, by.z ),
		subject.Calls( "move", idJson::Object( { { "by", by } } ) ) );
}

std::vector<editCall_t> idEditor::PaintCalls(
	const idEditorSelection &painted, const std::string &material ) const {
	return EditorSurfaces( *level, painted )
		.Calls( "brush.set",
			idJson::Object(
				{ { "material", idJson::FromUTF8( material ) } } ) );
}

void idEditor::MovePoints( const idVec3 &by ) {
	if ( Do( va( "Move %s by %g %g %g", tool.points.Name().c_str(), by.x, by.y,
				 by.z ),
			 tool.points.Calls( by ) ) ) {
		tool.points.Moved( by );
	}
}

void idEditor::SetMaterial( const std::string &material ) {
	const auto calls = PaintCalls( selection, material );
	if ( !calls.empty() ) {
		Do( "Paint with " + material, calls );
	}
}

/*
================
idEditor::MakeRoom

Six walls around what was a box, as thick as the grid. So the space in it is
what the user has drawn
================
*/
void idEditor::MakeRoom() {
	const editorSubject_t subject = EditorSubject( *level, selection );
	const float           thick = std::max( 8.0f, grid.size );
	const idBounds       &inside = subject.bounds;
	const idBounds        outside = inside.Expand( thick );

	std::vector<editCall_t> calls = subject.Calls( "delete", idJson::Object() );
	for ( int axis = 0; axis < 3; axis++ ) {
		for ( int side = 0; side < 2; side++ ) {
			// those on top and below cover the edges of the others
			idBounds wall = inside;
			for ( int i = 0; i < axis; i++ ) {
				wall[0][i] = outside[0][i];
				wall[1][i] = outside[1][i];
			}
			wall[side][axis] = outside[side][axis];
			wall[1 - side][axis] = inside[side][axis];

			calls.push_back( { "brush.create",
				idJson::Object( { { "map", subject.map },
					{ "material", idJson::FromUTF8( tool.material ) },
					{ "min", wall[0] }, { "max", wall[1] } } ) } );
		}
	}
	if ( const auto results = Do( "Make a room", calls ) ) {
		idJson walls = idJson::Array();
		for ( const idJson &result : results->GetArray() ) {
			if ( result.Find( "brush" ) ) {
				walls.Append( result );
			}
		}
		SelectNew( walls );
	}
}

/*
==============================================================================

    New things

==============================================================================
*/

// between two places for a thing, 0 is anywhere
float idEditor::SnapStep( bool isFree ) const {
	return grid.isSnapping != isFree ? grid.size : 0.0f;
}

/*
================
idEditor::PlaceIn

A point for something new, in front of what is seen at a pixel
================
*/
idVec3 idEditor::PlaceIn(
	const idEditorViewport &viewport, kitVec_t pixel, float step ) const {
	constexpr float AWAY = 32.0f; // from a wall, or a light is in it
	constexpr float NOTHING = 256.0f;

	const idEditorCamera &camera = viewport.camera;
	const editorRay_t     ray = camera.RayAt( pixel );
	idVec3                point;

	if ( camera.IsFlat() ) {
		// As deep as what the user works on. The middle of a level can be far
		// out of it, a side of a brush may have no end
		const idVec3 view = camera.Axis()[0];
		const idVec3 middle = selection.IsEmpty()
			? tool.LastMiddle()
			: level->Bounds( selection ).GetCenter();
		point = ray.start + view * ( ( middle - ray.start ) * view );
	} else {
		const auto distance = level->Distance( ray );
		point =
			ray.At( distance ? std::max( 0.0f, *distance - AWAY ) : NOTHING );
	}
	for ( int i = 0; i < 3; i++ ) {
		point[i] = EditorSnap_Round( point[i], step );
	}
	return point;
}

static std::string KeyText( const idVec3 &vector ) {
	return va( "%g %g %g", vector.x, vector.y, vector.z );
}

void idEditor::AddEntity( const std::string &className ) {
	idVec3 place = tool.LastMiddle();
	if ( menuPlace ) {
		place = *menuPlace;
	} else if ( const auto found = viewports.find( lastArea );
		found != viewports.end() ) {
		const idEditorCamera &camera = found->second.camera;
		place = PlaceIn( found->second,
			{ camera.Width() * 0.5f, camera.Height() * 0.5f }, SnapStep() );
	}

	if ( const auto made = Do( "Add " + className,
			 { { "entity.create",
				 idJson::Object( { { "map", level->Path() },
					 { "class", idJson::FromUTF8( className ) },
					 { "keys",
						 idJson::Object( { { "origin",
							 KeyText( place ) } } ) } } ) } } ) ) {
		SelectNew( *made );
	}
}

/*
================
idEditor::MakeEntity

The brushes that are selected become an entity: a door, a trigger. It turns
around the middle of them
================
*/
void idEditor::MakeEntity( const std::string &className ) {
	const editorSubject_t subject = EditorSubject( *level, selection );
	if ( subject.brushes.empty() ) {
		return;
	}

	const std::string name = level->Map().FreeName(
		UTF8ToLatin1( className ).value_or( className ) );
	idVec3 origin = subject.bounds.GetCenter();
	for ( int i = 0; i < 3; i++ ) {
		origin[i] = EditorSnap_Round( origin[i], 1.0f );
	}

	std::vector<editCall_t> calls = { { "entity.create",
		idJson::Object( { { "map", subject.map },
			{ "class", idJson::FromUTF8( className ) },
			{ "keys",
				idJson::Object( { { "name", name },
					{ "origin", KeyText( origin ) } } ) } } ) } };
	editorSubject_t         brushes = subject;
	brushes.numEntities = 0;
	calls.append_range(
		brushes.Calls( "assign", idJson::Object( { { "to", name } } ) ) );

	if ( Do( "Make a " + className, calls ) ) {
		if ( const auto made = level->Map().Resolve( name ) ) {
			selection.Set(
				std::vector<editorItem_t>{ { level->Map().IdOf( *made ) } } );
		}
	}
}

// the other way: the brushes of an entity are walls again
void idEditor::GiveToWorld() {
	const idEditMap        &map = level->Map();
	std::vector<editCall_t> calls;
	idJson                  gone = idJson::Array();

	for ( const int id : selection.Entities() ) {
		const int entity = map.IndexOf( id );
		if ( entity == -1 || map.NumPrimitives( entity ) == 0 ) {
			continue;
		}
		idJson all = idJson::Array();
		for ( int i = 0; i < map.NumPrimitives( entity ); i++ ) {
			all.Append( i );
		}
		calls.push_back( { "brush.assign",
			idJson::Object(
				{ { "map", level->Path() }, { "entity", map.Address( entity ) },
					{ "brushes", all }, { "to", "#0" } } ) } );
		gone.Append( map.Address( entity ) );
	}
	if ( calls.empty() ) {
		return;
	}
	calls.push_back( { "entity.delete",
		idJson::Object(
			{ { "map", level->Path() }, { "entities", gone } } ) } );

	if ( const auto results = Do( "Give brushes to the world", calls ) ) {
		SelectNew( *results );
	}
}
