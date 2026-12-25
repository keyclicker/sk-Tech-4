// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>
#include <ranges>

#include "EditorPicking.h"
#include "EditorViewport.h"

/*
==============================================================================

    What lies over the level

==============================================================================
*/

// A lamp: eight sides, as large as a box of that half size
static void AddLamp( idEditorLines &lines, const editorLook_t &look ) {
	constexpr float SIZE = 8.0f;

	idVec3 ends[2][3];
	for ( int i = 0; i < 3; i++ ) {
		idVec3 out = vec3_origin;
		out[i] = SIZE;
		ends[0][i] = look.origin - out;
		ends[1][i] = look.origin + out;
	}
	for ( int i = 0; i < 8; i++ ) {
		lines.Triangle( ends[i & 1][0], ends[( i >> 1 ) & 1][1],
			ends[( i >> 2 ) & 1][2], look.color.WithAlpha( 160 ) );
	}
	for ( int i = 0; i < 4; i++ ) {
		for ( int axis = 0; axis < 3; axis++ ) {
			lines.Line( ends[i & 1][axis],
				ends[( i >> 1 ) & 1][( axis + 1 ) % 3], look.color );
		}
	}
}

static void AddEntity( idEditorLines &lines, const editorLook_t &look ) {
	if ( look.isLight ) {
		AddLamp( lines, look );
	} else {
		lines.Box( look.bounds, look.origin, look.axis, look.color );
	}
}

/*
================
AddSpot

A light that shines on a target: a pyramid, its base is where the target is
================
*/
static void AddSpot(
	idEditorLines &lines, const editorLook_t &look, kitColor_t color ) {
	const auto corner = [&]( int i ) {
		const float right = i == 0 || i == 3 ? -1.0f : 1.0f;
		const float up = i < 2 ? -1.0f : 1.0f;
		return look.origin
			+ ( look.lightTarget + look.lightRight * right + look.lightUp * up )
			* look.axis;
	};
	for ( int i = 0; i < 4; i++ ) {
		lines.Line( look.origin, corner( i ), color );
		lines.Line( corner( i ), corner( ( i + 1 ) % 4 ), color );
	}
	lines.Line(
		look.origin, look.origin + look.lightTarget * look.axis, color );
}

static void AddShapes( idEditorLines &lines, const editorEntity_t &entity,
	kitColor_t color, float width = 1.0f ) {
	for ( const editorShapePtr_t &shape : entity.shapes ) {
		for ( size_t i = 0; i < shape->edges.size(); i += 2 ) {
			lines.Line( entity.ToWorld( shape->edges[i] ),
				entity.ToWorld( shape->edges[i + 1] ), color, width );
		}
	}
}

void idEditorOverlay::Update( const idEditorLevel &level,
	const idEditorSelection &selection, const kitTheme_t &newTheme ) {
	const bool isLevelSame =
		levelRevision == level.Revision() && theme == &newTheme;
	if ( isLevelSame && selectionRevision == selection.Revision() ) {
		return;
	}
	if ( theme != &newTheme ) {
		blocks.clear();
	}
	levelRevision = level.Revision();
	selectionRevision = selection.Revision();
	theme = &newTheme;
	revision++;

	if ( !isLevelSame ) {
		UpdateLevel( level );
	}
	UpdateSelection( level, selection );
}

/*
================
AddFace

Its edges, and a tint that lets one still see the texture
================
*/
static void AddFace( idEditorLines &lines, const idEditorLevel::face_t &face,
	kitColor_t color, float width ) {
	constexpr uint8_t TINT = 40;

	const std::vector<int> &indexes = face.surface.indexes;
	for ( size_t i = 0; i < indexes.size(); i += 3 ) {
		lines.Triangle( face.Point( indexes[i] ), face.Point( indexes[i + 1] ),
			face.Point( indexes[i + 2] ), color.WithAlpha( TINT ) );
	}

	const int num = static_cast<int>( face.surface.vertexes.size() );
	for ( int i = 0; i < num && !face.isPatch; i++ ) {
		lines.Line(
			face.Point( i ), face.Point( ( i + 1 ) % num ), color, width );
	}
}

/*
================
idEditorOverlay::UpdateSelection

A light shows how far it shines
================
*/
void idEditorOverlay::UpdateSelection(
	const idEditorLevel &level, const idEditorSelection &selection ) {
	constexpr float   WIDTH = 2.0f;
	constexpr uint8_t RADIUS_ALPHA = 110;

	const idEditorGeometry &geometry = level.Geometry();
	idEditorLines           lines;

	for ( size_t i = 1; i < leak.size(); i++ ) {
		lines.Line( leak[i - 1], leak[i], theme->bad, 2.0f * WIDTH );
	}

	for ( const editorItem_t &item : selection.Items() ) {
		const int index = geometry.IndexOf( item.id );
		if ( index == -1 ) {
			continue;
		}
		const editorEntity_t &entity = geometry.Entities()[index];
		const kitColor_t      color =
            item == selection.Active() ? theme->accentHover : theme->accent;

		if ( item.IsFace() ) {
			if ( const auto face = level.Face( item ) ) {
				AddFace( lines, *face, color, WIDTH );
			}
			continue;
		}
		if ( item.IsPrimitive() ) {
			lines.Segments(
				entity.shapes[item.primitive]->edges, color, WIDTH );
			continue;
		}
		AddShapes( lines, entity, color, WIDTH );

		const editorLook_t *look = level.Scene().Look( item.id );
		if ( !look ) {
			continue;
		}
		if ( entity.shapes.empty() ) {
			lines.Box( look->bounds, look->origin, look->axis, color, WIDTH );
		}
		if ( look->isLight && look->lightRadius == vec3_origin ) {
			AddSpot( lines, *look, color.WithAlpha( RADIUS_ALPHA ) );
		} else if ( look->isLight ) {
			lines.Box( idBounds( -look->lightRadius, look->lightRadius ),
				look->origin, look->axis, color.WithAlpha( RADIUS_ALPHA ) );
		}
	}
	selected.Set( lines );
}

/*
================
idEditorOverlay::UpdateWorld

The world has most of the lines, and a drag changes few of them. So they are in
blocks, and one with the same shapes as before stays
================
*/
void idEditorOverlay::UpdateWorld( const editorEntity_t &world ) {
	constexpr uint8_t ALPHA = 130; // there is so much of it
	constexpr size_t  SMALLEST = 256;
	constexpr size_t  MAX_BLOCKS = 32; // see idEditorDrawing::MAX_LAYERS

	const size_t size = std::max(
		SMALLEST, ( world.shapes.size() + MAX_BLOCKS - 1 ) / MAX_BLOCKS );

	const std::span all( world.shapes );
	size_t          numBlocks = 0;
	for ( size_t at = 0; at < all.size(); at += size ) {
		const auto shapes =
			all.subspan( at, std::min( size, all.size() - at ) );
		if ( numBlocks == blocks.size() ) {
			blocks.emplace_back( device );
		}
		block_t &block = blocks[numBlocks++];
		if ( std::ranges::equal( block.shapes, shapes ) ) {
			continue;
		}
		block.shapes.assign( shapes.begin(), shapes.end() );

		idEditorLines lines;
		for ( const editorShapePtr_t &shape : shapes ) {
			lines.Segments( shape->edges, theme->muted.WithAlpha( ALPHA ) );
		}
		block.lines.Set( lines );
	}
	while ( blocks.size() > numBlocks ) {
		blocks.pop_back();
	}
}

void idEditorOverlay::UpdateLevel( const idEditorLevel &level ) {
	const auto entities = level.Geometry().Entities();
	UpdateWorld( entities[0] );

	idEditorLines all;
	idEditorLines unseen;
	for ( const editorEntity_t &entity : entities.subspan( 1 ) ) {
		const editorLook_t *look = level.Scene().Look( entity.id );
		if ( !look ) {
			continue;
		}

		AddShapes( all, entity, look->color );
		if ( look->isGhost ) {
			AddShapes( unseen, entity, look->color );
		}
		if ( entity.shapes.empty() || look->isLight ) {
			AddEntity( all, *look );
			if ( look->isPoint || look->isLight ) {
				AddEntity( unseen, *look );
			}
		}
	}
	things.Set( all );
	marks.Set( unseen );
}

void idEditorOverlay::AddWire( std::vector<editorLayer_t> &layers ) const {
	for ( const block_t &block : blocks ) {
		layers.push_back( { .lines = &block.lines, .onTop = true } );
	}
	layers.push_back( { .lines = &things, .onTop = true } );
}

/*
==============================================================================

    Mouse and keyboard

==============================================================================
*/

idEditorViewport::idEditorViewport(
	const idKitDevice &device, kitImage_t image, editorViewKind_t kind )
	: camera( kind ),
	  shading(
		  camera.IsFlat() ? editorShading_t::WIRE : editorShading_t::EVEN ),
	  device( device ),
	  image( image ),
	  gridLines( device ),
	  toolLines( device ) {}

// what is at a pixel, or in the middle of the way if there is nothing
idVec3 idEditorViewport::PointAt(
	kitVec_t pixel, const idEditorLevel &level ) const {
	constexpr float NOTHING = 512.0f;

	const editorRay_t ray = camera.RayAt( pixel );
	if ( camera.IsFlat() ) {
		return ray.start;
	}
	return ray.At( level.Distance( ray ).value_or( NOTHING ) );
}

/*
================
idEditorViewport::Fly

As long as the right button is held
================
*/
void idEditorViewport::Fly( idKit &ui ) {
	constexpr double LONGEST = 0.1; // of a frame, or it is a jump

	const double now = ui.Platform().Time();
	const auto   seconds =
		static_cast<float>( std::min( now - flownUntil, LONGEST ) );
	flownUntil = now;

	const auto along = [&]( uint16_t forward, uint16_t back ) {
		return static_cast<float>(
			ui.IsKeyDown( forward ) - ui.IsKeyDown( back ) );
	};
	const idVec3 direction(
		along( 'W', 'S' ), along( 'A', 'D' ), along( 'E', 'Q' ) );
	camera.Fly( direction * speed * seconds );
}

void idEditorViewport::Move(
	idKit &ui, const kitSignal_t &signal, const idEditorLevel &level ) {
	if ( signal.pressed ) {
		// for a mouse without a middle button
		isSteering = signal.button != kitButton_t::LEFT
			|| ( signal.modifiers & KIT_ALT );
		lastDrag = {};
		pivot = PointAt( signal.mouse, level );
		flownUntil = ui.Platform().Time();
		ui.Used(); // the menu is for a click, and that isn't known yet
	}

	isFlying =
		signal.held && !camera.IsFlat() && signal.button == kitButton_t::RIGHT;
	if ( isFlying ) {
		Fly( ui );
	}

	// only a real drag, a click opens a menu at the mouse
	if ( const bool holds = signal.held && isSteering && signal.dragged;
		holds != holdsMouse ) {
		holdsMouse = holds;
		ui.Platform().HoldMouse( holds );
	}

	const kitVec_t moved = signal.drag - lastDrag;
	if ( signal.held && isSteering && moved != kitVec_t{} ) {
		lastDrag = signal.drag;
		if ( isFlying ) {
			camera.Look( moved );
		} else if ( camera.IsFlat() || ( signal.modifiers & KIT_SHIFT ) ) {
			camera.Pan( moved, pivot );
		} else {
			camera.Orbit( moved, pivot );
		}
	}

	if ( signal.wheel.y != 0.0f ) {
		if ( isFlying ) {
			speed = idMath::ClampFloat(
				25.0f, 6400.0f, speed * powf( 1.25f, -signal.wheel.y ) );
		} else {
			const idVec3 there = PointAt( signal.mouse, level );
			camera.Dolly( -signal.wheel.y, signal.mouse,
				( there - camera.Origin() ).Length() );
		}
		ui.Used();
	}
}

kitSignal_t idEditorViewport::Describe( idKit &ui, const idEditorLevel &level,
	const std::function<void( idKitItem &item )> &describe ) {
	idKitItem item =
		ui.Open( kitRole_t::IMAGE, EditorView_Name( camera.Kind() ), "view" );
	item->look = kitLook_t::IMAGE;
	item->image = image;
	item->layout.width = item->layout.height = KitGrow();
	node = item.Id();

	if ( const kitNode_t *last = ui.Last( node );
		last && !last->rect.IsEmpty() ) {
		camera.SetSize( last->rect.w, last->rect.h );
	}
	const kitSignal_t signal =
		ui.Behave( item, KIT_FOCUSABLE | KIT_TRACKS | KIT_ANY_BUTTON );
	mouse = signal.hovered || signal.held ? std::optional( signal.mouse )
										  : std::nullopt;
	Move( ui, signal, level );
	describe( item );
	return signal;
}

/*
==============================================================================

    Drawing

==============================================================================
*/

/*
================
idEditorViewport::MakeGrid

Lines are never too dense: those of the next larger size stay. Every eighth is
stronger, and those through the middle of the world have the color of an axis
================
*/
void idEditorViewport::MakeGrid(
	const scene_t &scene, idEditorLines &lines ) const {
	constexpr int   STRONGER = 8;
	constexpr float FLOOR_LINES = 64.0f; // to each side in the camera

	const bool isFlat = camera.IsFlat();
	float      step = scene.grid.size;
	while ( isFlat && step < 6.0f * camera.Zoom() * scene.scale ) {
		step *= 2.0f;
	}

	// the two axes of the plane, and how much of it to cover
	const idMat3 axis = camera.Axis();
	const int    right = camera.Kind() == editorViewKind_t::SIDE ? 1 : 0;
	const int    up = camera.Kind() == editorViewKind_t::CAMERA
            || camera.Kind() == editorViewKind_t::TOP
		   ? 1
		   : 2;
	const float  reach[2] = {
        isFlat ? camera.Width() * camera.Zoom() * 0.5f : FLOOR_LINES * step,
		isFlat ? camera.Height() * camera.Zoom() * 0.5f : FLOOR_LINES * step,
	};
	const idVec3 middle = camera.Origin();

	// behind everything
	idVec3 plane = isFlat ? axis[0] * 60000.0f : vec3_origin;

	const int  axes[2] = { right, up };
	const auto addLines = [&]( int along, float distance, uint8_t alpha ) {
		const int   a = axes[along];
		const int   b = axes[1 - along];
		const float begin =
			ceilf( ( middle[a] - reach[along] ) / distance ) * distance;
		for ( float at = begin; at <= middle[a] + reach[along];
			at += distance ) {
			idVec3 from = plane;
			idVec3 to = plane;
			from[a] = to[a] = at;
			from[b] = middle[b] - reach[1 - along];
			to[b] = middle[b] + reach[1 - along];

			kitColor_t color = scene.theme.muted.WithAlpha( alpha );
			if ( at == 0.0f ) {
				color = b == 0 ? kitColor_t{ 200, 80, 80, 200 }
					: b == 1   ? kitColor_t{ 90, 170, 80, 200 }
							   : kitColor_t{ 80, 120, 220, 200 };
			}
			lines.Line( from, to, color );
		}
	};
	for ( int along = 0; along < 2; along++ ) {
		addLines( along, step, 36 );
		addLines( along, step * STRONGER, 60 );
	}
}

void idEditorViewport::Resize( int width, int height ) {
	if ( picture && picture->Width() == width && picture->Height() == height ) {
		return;
	}
	picture = std::make_unique<idKitPicture>( device, width, height );
	camera.SetSize( static_cast<float>( width ), static_cast<float>( height ) );
	isStale = true;
}

bool idEditorViewport::Draw( idEditorDrawing &drawing, const scene_t &scene ) {
	const drawn_t wanted = {
		.revision = scene.overlay.Revision(),
		.milliseconds = scene.milliseconds,
		.shading = shading,
		.origin = camera.Origin(),
		.angles = camera.Angles(),
		.zoom = camera.Zoom(),
		.gridSize = scene.grid.isShown ? scene.grid.size : 0.0f,
		.hasMarks = scene.hasMarks,
		.theme = &scene.theme,
	};
	if ( !isStale && drawn == wanted && drawnTool == scene.tool ) {
		return false;
	}
	drawn = wanted;
	drawnTool = scene.tool;
	isStale = false;

	idEditorLines grid;
	if ( scene.grid.isShown ) {
		MakeGrid( scene, grid );
	}
	gridLines.Set( grid );
	toolLines.Set( scene.tool );

	const bool isWire = shading == editorShading_t::WIRE;

	// what is selected can be told behind a wall, but not as well
	std::vector<editorLayer_t> layers = { { .lines = &gridLines } };
	if ( isWire ) {
		scene.overlay.AddWire( layers );
		layers.push_back(
			{ .lines = &scene.overlay.Selected(), .onTop = true } );
	} else {
		if ( scene.hasMarks ) {
			layers.push_back( { .lines = &scene.overlay.Marks() } );
		}
		layers.push_back( { .lines = &scene.overlay.Selected(),
			.onTop = true,
			.fade = 0.35f } );
		layers.push_back( { .lines = &scene.overlay.Selected() } );
	}
	layers.push_back( { .lines = &toolLines, .onTop = true } );

	const auto render = [&]() {
		scene.level.Scene().Render( camera,
			shading == editorShading_t::LIT ? editorLighting_t::LEVEL
											: editorLighting_t::EVEN,
			scene.milliseconds );
	};
	drawing.Draw( *picture, camera, scene.theme.field,
		isWire ? std::function<void()>() : render, layers );
	return true;
}
