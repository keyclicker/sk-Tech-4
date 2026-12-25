// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>
#include <cmath>
#include <ranges>

#include "EditorPicking.h"
#include "EditorTool.h"

/*
==============================================================================

    What it works on

==============================================================================
*/

std::string editorSubject_t::Name() const {
	const int num = numEntities + static_cast<int>( brushes.size() );
	if ( num != 1 ) {
		return std::to_string( num ) + " things";
	}
	return numEntities == 1 ? entities.GetArray()[0].GetUTF8() : "a brush";
}

std::vector<editCall_t> editorSubject_t::Calls(
	std::string_view verb, const idJson &parms ) const {
	std::vector<editCall_t> calls;
	const auto              add = [&]( std::string_view noun, const char *parm,
                         idJson which ) {
        idJson all = parms;
        all.Set( "map", map );
        all.Set( parm, std::move( which ) );
        calls.push_back( { std::string( noun ) + "." + std::string( verb ),
            std::move( all ) } );
	};

	if ( !brushes.empty() ) {
		idJson numbers = idJson::Array();
		for ( const int brush : brushes ) {
			numbers.Append( brush );
		}
		add( "brush", "brushes", std::move( numbers ) );
		calls.back().parms.Set( "entity", "#0" );
	}
	if ( numEntities > 0 ) {
		add( "entity", "entities", entities );
	}
	return calls;
}

/*
================
EditorSubject

One entity turns around its origin, and that is what comes to lie on the grid.
Of anything else it is the middle, and a corner
================
*/
editorSubject_t EditorSubject(
	const idEditorLevel &level, const idEditorSelection &selection ) {
	const idEditMap  &map = level.Map();
	const auto        entities = level.Geometry().Entities();
	const std::vector ids = selection.Entities();

	editorSubject_t subject = { .map = level.Path(),
		.brushes = selection.Primitives(),
		.entities = idJson::Array(),
		.bounds = level.Bounds( selection ) };
	subject.hasSize = !subject.brushes.empty();

	const editorEntity_t *only = nullptr;
	for ( const int id : ids ) {
		const int index = map.IndexOf( id );
		if ( index == -1 ) {
			continue;
		}
		subject.entities.Append( map.Address( index ) );
		subject.numEntities++;
		subject.hasSize |= !entities[index].shapes.empty();
		only = &entities[index];
	}
	if ( subject.IsEmpty() ) {
		return subject;
	}

	if ( subject.bounds.IsCleared() && only ) {
		subject.bounds = idBounds( only->origin );
	}
	subject.pivot = subject.bounds.GetCenter();
	subject.reference = subject.bounds[0];

	if ( subject.numEntities == 1 && subject.brushes.empty() ) {
		const editorLook_t *look = level.Scene().Look( only->id );
		if ( only->shapes.empty() ) {
			subject.pivot = only->origin;
		}
		subject.reference = only->origin;

		if ( look && look->isLight && look->lightRadius != vec3_origin ) {
			subject.isLight = subject.hasSize = true;
			subject.bounds = idBounds( only->origin - look->lightRadius,
				only->origin + look->lightRadius );
		}
	}
	return subject;
}

/*
==============================================================================

    Beginning

==============================================================================
*/

// the axis that a flat view looks along, or up
static int ViewAxis( const idEditorCamera &camera ) {
	const idVec3 view = camera.Axis()[0];
	return !camera.IsFlat()              ? 2
		: idMath::Fabs( view[0] ) > 0.5f ? 0
		: idMath::Fabs( view[1] ) > 0.5f ? 1
										 : 2;
}

bool idEditorTool::HasHandles( const editorSubject_t &of ) const {
	return !of.IsEmpty() && kind != editorTool_t::CUT
		&& ( HandleKind() != editorTool_t::SCALE || of.hasSize );
}

void idEditorTool::Follow(
	const idEditorLevel &level, const idEditorSelection &selection ) {
	if ( kind == editorTool_t::POINT ) {
		points.Follow( level, selection, IsBusy() );
	}
}

void idEditorTool::Open( std::string step ) {
	if ( !gesture ) {
		gesture = std::make_unique<idEditGesture>( session, std::move( step ) );
	}
}

void idEditorTool::Start( const view_t &view, editorTool_t what,
	editorGrip_t grip, kitVec_t pixel, const idVec3 &anchor ) {
	doing = what;
	from = mouse = pixel;
	motion = {};
	typed.clear();
	drag.emplace( grip, pixel, subject.bounds, anchor, subject.reference );
	Open( std::string( EditorTool_Name( what ) ) + " " + name );
}

// the face in front, if it is selected
static std::optional<editorItem_t> FaceUnder(
	const idEditorTool::view_t &view, kitVec_t pixel ) {
	const std::vector<editorItem_t> under =
		view.level.PickFaces( view.camera.RayAt( pixel ) );
	return !under.empty() && view.selection.Contains( under.front() )
		? std::optional( under.front() )
		: std::nullopt;
}

// by itself, or with its brush or its entity
static bool IsSelected(
	const idEditorSelection &selection, const editorItem_t &face ) {
	return selection.Contains( face )
		|| selection.Contains( { face.id, face.primitive } )
		|| selection.Contains( { face.id } );
}

// What is in front there, and in a flat view all of its rectangle
bool idEditorTool::IsOnSelection( const view_t &view, kitVec_t pixel ) {
	if ( view.selection.IsEmpty() ) {
		return false;
	}
	if ( view.selection.HasFaces() ) {
		return !view.camera.IsFlat() && FaceUnder( view, pixel ).has_value();
	}

	const std::vector<editorItem_t> under =
		view.level.Pick( { view.camera, view.camera.IsFlat(), true }, pixel );
	if ( !under.empty() && view.selection.Contains( under[0] ) ) {
		return true;
	}
	const auto rect = EditorPicking_RectOf( view.camera,
		view.level.Bounds( view.selection ), vec3_origin, mat3_identity );
	return view.camera.IsFlat() && rect && rect->Contains( pixel );
}

/*
================
idEditorTool::Press

A handle, or what is selected itself: it goes along in the plane of a flat
view, and over the floor in the camera
================
*/
bool idEditorTool::Press( const view_t &view, kitVec_t pixel ) {
	if ( IsBusy() ) {
		return true; // a click that ends what a key has begun
	}
	if ( kind == editorTool_t::POINT ) {
		return PressPoints( view, pixel );
	}
	if ( kind == editorTool_t::CUT ) {
		return StartCut( view, pixel );
	}
	if ( view.selection.HasFaces() ) {
		return PressFace( view, pixel );
	}
	if ( kind == editorTool_t::FACE && !view.camera.IsFlat() ) {
		return false; // it selects one
	}
	subject = EditorSubject( view.level, view.selection );
	name = subject.Name();

	if ( HasHandles( subject ) ) {
		const idEditorHandles handles( HandleKind(), view.camera,
			subject.bounds, subject.pivot, view.scale );
		if ( const std::optional<editorGrip_t> grip = handles.Hit( pixel ) ) {
			Start( view, HandleKind(), *grip, pixel, subject.pivot );
			return true;
		}
	}
	if ( kind == editorTool_t::BRUSH ) {
		StartBrush( view, pixel );
		return isDrawing;
	}

	if ( !IsOnSelection( view, pixel ) ) {
		return false;
	}

	idVec3 anchor = subject.pivot;
	if ( !view.camera.IsFlat() ) {
		anchor = PointUnder( view, pixel ).value_or( anchor );
	}
	Start( view, editorTool_t::MOVE,
		{ editorGrip_t::PLANE, ViewAxis( view.camera ) }, pixel, anchor );
	return true;
}

bool idEditorTool::PressFace( const view_t &view, kitVec_t pixel ) {
	if ( kind == editorTool_t::BRUSH ) {
		StartBrush( view, pixel );
		return isDrawing;
	}

	const std::optional<editorItem_t> face =
		view.camera.IsFlat() ? std::nullopt : FaceUnder( view, pixel );
	if ( !face ) {
		return false;
	}
	StartFace( view, *face, pixel, PointUnder( view, pixel ) );
	return true;
}

/*
================
idEditorTool::StartFace

Along its normal, and all others that are selected along theirs. A patch has
nowhere to go
================
*/
void idEditorTool::StartFace( const view_t &view, const editorItem_t &item,
	kitVec_t pixel, const std::optional<idVec3> &anchor ) {
	const editorSurfaces_t surfaces =
		EditorSurfaces( view.level, view.selection );
	const auto face = view.level.Face( item );
	if ( !face || !surfaces.Has( editorSurfaces_t::SIDES ) ) {
		error = "A patch has no sides that move, its points do";
		return;
	}
	name = surfaces.Name();
	prepared = surfaces.Calls(
		"brush.reshape", idJson::Object(), editorSurfaces_t::SIDES );

	const idVec3 corner = face->Point( 0 );
	subject = { .map = view.level.Path(),
		.bounds = idBounds( corner ),
		.pivot = anchor.value_or( corner ),
		.reference = corner };
	Start( view, editorTool_t::FACE,
		{ .type = editorGrip_t::NORMAL, .direction = face->Normal() }, pixel,
		subject.pivot );
}

/*
================
idEditorTool::PressPoints

The handles of those that are chosen, or a point, which is chosen then. Beside
of them a drag makes a box
================
*/
bool idEditorTool::PressPoints( const view_t &view, kitVec_t pixel ) {
	if ( points.HasChosen() ) {
		const idBounds        bounds = points.ChosenBounds();
		const idEditorHandles handles( editorTool_t::MOVE, view.camera, bounds,
			bounds.GetCenter(), view.scale );
		if ( const std::optional<editorGrip_t> grip = handles.Hit( pixel ) ) {
			StartPoints( view, *grip, pixel, bounds.GetCenter() );
			return true;
		}
	}

	const std::vector<idVec3> hit =
		points.Hit( view.camera, pixel, view.scale );
	if ( hit.empty() ) {
		return false;
	}
	if ( !points.IsChosen( hit ) ) {
		points.Choose( hit, false );
	}
	StartPoints( view, { editorGrip_t::PLANE, ViewAxis( view.camera ) }, pixel,
		hit.front() );
	return true;
}

void idEditorTool::StartPoints( const view_t &view, editorGrip_t grip,
	kitVec_t pixel, const idVec3 &anchor ) {
	const idBounds bounds = points.ChosenBounds();

	name = points.Name();
	prepared = points.Calls( vec3_origin );
	subject = { .map = view.level.Path(),
		.bounds = bounds,
		.pivot = anchor,
		.reference = anchor };
	Start( view, editorTool_t::POINT, grip, pixel, anchor );
}

editorGrip_t idEditorTool::DefaultGrip( const view_t &view ) const {
	switch ( doing ) {
		case editorTool_t::ROTATE:
			return { editorGrip_t::RING, ViewAxis( view.camera ) };
		case editorTool_t::SCALE: return { editorGrip_t::WHOLE };
		default: return { editorGrip_t::PLANE, ViewAxis( view.camera ) };
	}
}

void idEditorTool::Begin(
	const view_t &view, editorTool_t what, kitVec_t pixel ) {
	Cancel();
	if ( HasPoints() ) {
		if ( what != editorTool_t::MOVE ) {
			error = "Points can be moved, and nothing else";
			return;
		}
		StartPoints( view, DefaultGrip( view ), pixel,
			points.ChosenBounds().GetCenter() );
		isByKey = true;
		return;
	}
	if ( view.selection.HasFaces() ) {
		if ( what != editorTool_t::MOVE ) {
			error = "A face can be moved, and nothing else";
			return;
		}
		StartFace( view, view.selection.Active(), pixel, std::nullopt );
		isByKey = IsBusy();
		return;
	}
	subject = EditorSubject( view.level, view.selection );
	name = subject.Name();
	if ( subject.IsEmpty() ) {
		return;
	}
	if ( what == editorTool_t::SCALE && !subject.hasSize ) {
		error = subject.Name() + " has the size of its model";
		return;
	}
	doing = what;
	isByKey = true;
	Start( view, what, DefaultGrip( view ), pixel, subject.pivot );
}

void idEditorTool::Limit( const view_t &view, int axis ) {
	if ( isDrawing || doing == editorTool_t::FACE ) {
		return; // it knows only one way
	}
	const auto limited = doing == editorTool_t::ROTATE ? editorGrip_t::RING
		: doing == editorTool_t::SCALE                 ? editorGrip_t::STRETCH
													   : editorGrip_t::LINE;
	const editorGrip_t grip = { limited, axis };

	const kitVec_t    now = mouse;
	const std::string number = typed;
	Start( view, doing, drag->Grip() == grip ? DefaultGrip( view ) : grip, from,
		subject.pivot );
	typed = number;
	if ( typed.empty() ) {
		Drag( view, now, false );
	} else {
		mouse = now;
		Type( '\0' );
	}
}

/*
==============================================================================

    Going on

==============================================================================
*/

void idEditorTool::Want( const editorMotion_t &wanted ) {
	motion = wanted;
	isWaiting = true;
}

void idEditorTool::Drag( const view_t &view, kitVec_t pixel, bool isFree ) {
	constexpr float DEGREES = 15.0f;

	mouse = pixel;
	if ( isDrawing ) {
		doing == editorTool_t::CUT ? DrawCut( view, pixel, isFree )
								   : DrawBrush( view, pixel, isFree );
		return;
	}
	if ( !drag || !typed.empty() ) {
		return;
	}
	const bool isSnapping = view.grid.isSnapping != isFree;
	Want( drag->To( view.camera, pixel,
		{ .grid = isSnapping ? view.grid.size : 0.0f,
			.degrees = isSnapping ? DEGREES : 0.0f } ) );
}

// Letters of a number. Those that make none yet are kept, `-` for one
void idEditorTool::Type( char letter ) {
	if ( letter != '\0' ) {
		typed += letter;
	}

	float number = 0.0f;
	if ( sscanf( typed.c_str(), "%f", &number ) != 1 ) {
		number = doing == editorTool_t::SCALE ? 1.0f : 0.0f;
	}
	Want( drag->ToNumber( number ) );
}

void idEditorTool::EraseTyped() {
	if ( !typed.empty() ) {
		typed.pop_back();
		Type( '\0' );
	}
}

/*
================
idEditorTool::Calls
================
*/
std::vector<editCall_t> idEditorTool::Calls() const {
	if ( isDrawing && doing == editorTool_t::CUT ) {
		return cut.Calls( keep );
	}
	if ( isDrawing ) {
		return { BrushCall() };
	}
	if ( motion.IsNothing() ) {
		return {};
	}

	switch ( doing ) {
		case editorTool_t::ROTATE: {
			idVec3 axis = vec3_origin;
			axis[drag->Grip().axis] = 1.0f;
			return subject.Calls( "rotate",
				idJson::Object( { { "degrees", motion.degrees },
					{ "axis", axis }, { "about", motion.about } } ) );
		}
		case editorTool_t::SCALE: {
			if ( !subject.isLight ) {
				return subject.Calls( "scale",
					idJson::Object( { { "factors", motion.factors },
						{ "about", motion.about } } ) );
			}
			// both sides follow, the light stays where it is
			idVec3 radius = ( subject.bounds[1] - subject.bounds[0] ) * 0.5f;
			for ( int i = 0; i < 3; i++ ) {
				radius[i] *= motion.factors[i];
			}
			return { { "entity.set",
				idJson::Object( { { "map", subject.map },
					{ "entity", subject.entities.GetArray()[0] },
					{ "keys",
						idJson::Object( { { "light_radius",
							va( "%g %g %g", radius.x, radius.y,
								radius.z ) } } ) } } ) } };
		}
		case editorTool_t::FACE:
		case editorTool_t::POINT: {
			std::vector<editCall_t> calls = prepared;
			for ( editCall_t &call : calls ) {
				call.parms.Set( "by", motion.by );
			}
			return calls;
		}
		default:
			return subject.Calls(
				"move", idJson::Object( { { "by", motion.by } } ) );
	}
}

bool idEditorTool::Apply() {
	if ( !std::exchange( isWaiting, false ) ) {
		return false;
	}

	const std::vector<editCall_t> calls = Calls();
	if ( calls.empty() ) {
		gesture->TakeBack();
		made.reset();

		const bool isPast = isDrawing && cut.IsLine();
		if ( isPast ) {
			error = cut.Text();
		}
		return std::exchange( hasDone, false ) || isPast;
	}

	const editAnswer_t answer = gesture->Try( calls );
	hasDone = answer.result.has_value();
	if ( !hasDone ) {
		error = answer.result.error().message;
	} else if ( isDrawing ) {
		made = *answer.result->Find( "results" );
	}
	return true;
}

/*
==============================================================================

    The end

==============================================================================
*/

void idEditorTool::Forget() {
	gesture.reset();
	drag.reset();
	typed.clear();
	isDrawing = isByKey = isWaiting = hasDone = false;
}

std::string idEditorTool::Finish() {
	Apply();

	std::string name;
	if ( hasDone ) {
		gesture->Commit();
		name = Text();
		if ( doing == editorTool_t::POINT ) {
			points.Moved( motion.by );
		}
		if ( isDrawing && doing == editorTool_t::BRUSH ) {
			RememberBrush( BrushBounds() );
		}
	}
	Forget();
	return name;
}

void idEditorTool::Cancel() {
	made.reset();
	Forget();
}

std::string idEditorTool::Text() const {
	if ( isDrawing && doing == editorTool_t::CUT ) {
		return cut.Text();
	}
	if ( isDrawing ) {
		const idBounds bounds = BrushBounds();
		const idVec3   size = bounds[1] - bounds[0];
		return va( "%s %g x %g x %g",
			shape == editorForm_t::BOX ? "Brush" : "Patch", size.x, size.y,
			size.z );
	}
	if ( !drag ) {
		return {};
	}

	constexpr const char *AXES[] = { "X", "Y", "Z" };
	std::string           text;
	switch ( doing ) {
		case editorTool_t::ROTATE:
			text = va( "Rotate %s by %g° around %s", name.c_str(),
				motion.degrees, AXES[drag->Grip().axis] );
			break;
		case editorTool_t::SCALE: {
			idVec3 size = subject.bounds[1] - subject.bounds[0];
			for ( int i = 0; i < 3; i++ ) {
				size[i] *= motion.factors[i];
			}
			text = va( "Size of %s: %g x %g x %g", name.c_str(), size.x, size.y,
				size.z );
			break;
		}
		default:
			text = va( "Move %s by %g %g %g", name.c_str(), motion.by.x,
				motion.by.y, motion.by.z );
			break;
	}
	return typed.empty() ? text : text + "   [" + typed + "]";
}

/*
==============================================================================

    New brushes

    A rectangle in a flat view, as deep as the last brush. In the camera it is
    the floor of one that is as high as the last

==============================================================================
*/

std::optional<idVec3> idEditorTool::PointUnder(
	const view_t &view, kitVec_t pixel ) const {
	const editorRay_t ray = view.camera.RayAt( pixel );
	return view.level.Distance( ray ).transform(
		[&]( float distance ) { return ray.At( distance ); } );
}

void idEditorTool::WorkAt( const idBounds &bounds, bool isBrush ) {
	constexpr float WHOLE = 8.0f;

	if ( bounds.IsCleared() ) {
		return;
	}
	if ( !IsBusy() ) {
		lastMiddle = bounds.GetCenter();
	}
	if ( isBrush || IsBusy() ) {
		if ( !IsBusy() ) {
			RememberBrush( bounds );
		}
		return;
	}
	for ( int i = 0; i < 3; i++ ) {
		const float depth = lastBrush[1][i] - lastBrush[0][i];
		lastBrush[0][i] = EditorSnap_Round( bounds[0][i], WHOLE );
		lastBrush[1][i] = lastBrush[0][i] + depth;
	}
}

// a patch can be flat, and a brush of no depth is none
void idEditorTool::RememberBrush( const idBounds &bounds ) {
	for ( int i = 0; i < 3; i++ ) {
		const float depth = bounds[1][i] - bounds[0][i];
		const float old = lastBrush[1][i] - lastBrush[0][i];
		lastBrush[0][i] = bounds[0][i];
		lastBrush[1][i] = bounds[0][i] + ( depth > 0.0f ? depth : old );
	}
}

/*
================
idEditorTool::BrushCall

A shape goes along the view. Its open side is where the user began to draw, and
a flat one looks at the user
================
*/
editCall_t idEditorTool::BrushCall() const {
	static constexpr const char *SHAPES[] = { nullptr, "flat", "bevel",
		"endcap", "cylinder" };
	static constexpr const char *AXES[] = { "x", "y", "z" };

	const idBounds bounds = BrushBounds();
	idJson         parms = idJson::Object( {
        { "map", subject.map },
        { "material", idJson::FromUTF8( material ) },
        { "min", bounds[0] },
        { "max", bounds[1] },
    } );
	if ( shape == editorForm_t::BOX ) {
		return { "brush.create", std::move( parms ) };
	}

	parms.Set( "shape", SHAPES[static_cast<int>( shape )] );
	parms.Set( "axis", AXES[depthAxis] );
	if ( shape == editorForm_t::FLAT ) {
		parms.Set( "inside", isAlongAxis );
		return { "patch.create", std::move( parms ) };
	}

	const idVec3 way = corners[1] - corners[0];
	const bool   isLeft = way[( depthAxis + 1 ) % 3] < 0.0f;
	const bool   isDown = way[( depthAxis + 2 ) % 3] < 0.0f;
	const int    quarters = isDown ? ( isLeft ? 2 : 3 ) : ( isLeft ? 1 : 0 );
	parms.Set( "turn", quarters * 90 );
	return { "patch.create", std::move( parms ) };
}

void idEditorTool::StartBrush( const view_t &view, kitVec_t pixel ) {
	subject = { .map = view.level.Path() };
	depthAxis = ViewAxis( view.camera );

	const editorRay_t ray = view.camera.RayAt( pixel );
	isAlongAxis = ray.direction[depthAxis] > 0.0f;
	if ( view.camera.IsFlat() ) {
		corners[0] = ray.start;
	} else if ( const auto point = PointUnder( view, pixel ) ) {
		corners[0] = *point;
	} else {
		return; // the sky has no floor
	}

	const float grid = view.grid.isSnapping ? view.grid.size : 0.0f;
	for ( int i = 0; i < 3; i++ ) {
		corners[0][i] = EditorSnap_Round( corners[0][i], grid );
	}
	if ( view.camera.IsFlat() ) {
		corners[0][depthAxis] = lastBrush[0][depthAxis];
	}
	corners[1] = corners[0];
	corners[1][depthAxis] += lastBrush[1][depthAxis] - lastBrush[0][depthAxis];

	doing = editorTool_t::BRUSH;
	isDrawing = true;
	Open( "Draw a brush" );
}

void idEditorTool::DrawBrush(
	const view_t &view, kitVec_t pixel, bool isFree ) {
	const editorRay_t ray = view.camera.RayAt( pixel );

	idVec3 point = ray.start;
	if ( !view.camera.IsFlat() ) {
		const idPlane floor( 0.0f, 0.0f, 1.0f, -corners[0].z );
		const auto    distance = ray.Hit( floor );
		if ( !distance ) {
			return;
		}
		point = ray.At( *distance );
	}

	const float grid = view.grid.isSnapping != isFree ? view.grid.size : 0.0f;
	for ( int i = 0; i < 3; i++ ) {
		if ( i != depthAxis ) {
			corners[1][i] = EditorSnap_Round( point[i], grid );
		}
	}
	const idVec3 size = corners[1] - corners[0];
	if ( size.x != 0.0f && size.y != 0.0f && size.z != 0.0f ) {
		isWaiting = true;
	}
}

idBounds idEditorTool::BrushBounds() const {
	idBounds bounds( corners[0] );
	bounds.AddPoint( corners[1] );
	return bounds;
}

/*
==============================================================================

    Cuts

==============================================================================
*/

/*
================
idEditorTool::StartCut

Anywhere in a flat view, and in the camera on a face of what is selected.
Elsewhere a click selects
================
*/
bool idEditorTool::StartCut( const view_t &view, kitVec_t pixel ) {
	if ( !cut.Take( view.level, view.selection ) ) {
		return false;
	}

	const editorRay_t     ray = view.camera.RayAt( pixel );
	idPlane               paper;
	std::optional<idVec3> point;
	if ( view.camera.IsFlat() ) {
		paper.SetNormal( -ray.direction );
		paper.FitThroughPoint(
			view.level.Bounds( view.selection ).GetCenter() );
		point = ray.start;
	} else {
		const std::vector<editorItem_t> faces = view.level.PickFaces( ray );
		const auto                      face =
            faces.empty() ? std::nullopt : view.level.Face( faces.front() );
		if ( !face || face->isPatch
			|| !IsSelected( view.selection, faces.front() ) ) {
			return false;
		}
		paper.SetNormal( face->Normal() );
		paper.FitThroughPoint( face->Point( 0 ) );
		point = PointUnder( view, pixel );
	}
	if ( !point ) {
		return false;
	}

	cut.Begin( paper, *point, view.grid.isSnapping ? view.grid.size : 0.0f );
	subject = {};
	doing = editorTool_t::CUT;
	isDrawing = true;
	Open( "Cut brushes" );
	return true;
}

void idEditorTool::DrawCut( const view_t &view, kitVec_t pixel, bool isFree ) {
	const editorRay_t ray = view.camera.RayAt( pixel );
	const auto        distance = ray.Hit( cut.Paper() );
	if ( !distance && !view.camera.IsFlat() ) {
		return;
	}
	cut.Draw( ray.At( distance.value_or( 0.0f ) ),
		view.grid.isSnapping != isFree ? view.grid.size : 0.0f );
	isWaiting = true;
}

/*
==============================================================================

    What there is to see

==============================================================================
*/

void idEditorTool::AddLines( const view_t &view, std::optional<kitVec_t> at,
	idEditorLines &lines ) const {
	constexpr float      ENDLESS = 8192.0f;
	constexpr kitColor_t GUIDE = { 255, 214, 90, 150 };

	if ( drag ) {
		// the axis that it is limited to
		const editorGrip_t &grip = drag->Grip();
		if ( grip.type == editorGrip_t::LINE
			|| grip.type == editorGrip_t::STRETCH ) {
			idVec3 out = vec3_origin;
			out[grip.axis] = ENDLESS;
			const idVec3 middle = subject.pivot + motion.by;
			lines.Line( middle - out, middle + out, GUIDE );
		} else if ( grip.type == editorGrip_t::NORMAL ) {
			const idVec3 middle = subject.pivot + motion.by;
			const idVec3 out = grip.direction * 64.0f;
			lines.Line( middle - out, middle + out, GUIDE, 2.0f );
		}
	}
	if ( isDrawing && doing == editorTool_t::CUT ) {
		cut.AddLines( GUIDE, lines );
		return;
	}
	if ( kind == editorTool_t::POINT ) {
		AddPoints( view, at, lines );
		return;
	}
	if ( isByKey || view.selection.IsEmpty() ) {
		return;
	}

	const editorSubject_t now = EditorSubject( view.level, view.selection );
	if ( !HasHandles( now ) ) {
		return;
	}
	const idEditorHandles handles(
		HandleKind(), view.camera, now.bounds, now.pivot, view.scale );

	std::optional<editorGrip_t> hot;
	if ( drag ) {
		hot = drag->Grip();
	} else if ( at ) {
		hot = handles.Hit( *at );
	}
	handles.AddLines( lines, hot );
}

void idEditorTool::AddPoints( const view_t &view, std::optional<kitVec_t> at,
	idEditorLines &lines ) const {
	const idVec3 by = hasDone ? motion.by : vec3_origin;
	points.AddLines( view.camera, view.scale, by, lines );
	if ( isByKey || !points.HasChosen() ) {
		return;
	}

	const idBounds        bounds = points.ChosenBounds() + by;
	const idEditorHandles handles( editorTool_t::MOVE, view.camera, bounds,
		bounds.GetCenter(), view.scale );
	handles.AddLines( lines,
		drag     ? std::optional( drag->Grip() )
			: at ? handles.Hit( *at )
				 : std::nullopt );
}
