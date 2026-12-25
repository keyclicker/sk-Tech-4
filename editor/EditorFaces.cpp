// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include "Editor.h"

/*
==============================================================================

    Faces: what the user can do with them

==============================================================================
*/

/*
================
idEditor::SelectFaces

All faces of the brushes that are selected, or the brushes of the faces
================
*/
void idEditor::SelectFaces( bool wantsFaces ) {
	const auto               &geometry = level->Geometry();
	std::vector<editorItem_t> items;

	for ( const editorItem_t &item : selection.Items() ) {
		const int index = geometry.IndexOf( item.id );
		if ( index == -1 ) {
			continue;
		}
		if ( !wantsFaces ) {
			items.push_back( index == 0
					? editorItem_t{ item.id, item.primitive }
					: editorItem_t{ item.id } );
			continue;
		}

		const auto &shapes = geometry.Entities()[index].shapes;
		const int   num = static_cast<int>( shapes.size() );
		for ( int i = 0; i < num; i++ ) {
			if ( item.IsPrimitive() && item.primitive != i ) {
				continue;
			}
			const auto &surfaces = shapes[i]->surfaces;
			for ( int j = 0; j < static_cast<int>( surfaces.size() ); j++ ) {
				items.push_back( { item.id, i, j } );
			}
		}
	}
	selection.Set( {} );
	selection.Add( items );
	if ( wantsFaces ) {
		tool.kind = editorTool_t::FACE;
	}
}

// By the grid, as one looks at the face
void idEditor::MoveTexture( int right, int up ) {
	const editorSurfaces_t surfaces = EditorSurfaces( *level, selection );
	const float            step = grid.size;

	Do( va( "Move the texture of %s by %g %g", surfaces.Name().c_str(),
			right * step, up * step ),
		surfaces.Calls( "texture.move",
			idJson::Object(
				{ { "right", right * step }, { "up", up * step } } ) ) );
}

/*
================
idEditor::AlignToFace

The texture goes on to the face at a pixel, and that is the next one to go on
from: so a room is done by going around in it
================
*/
void idEditor::AlignToFace( const idEditorViewport &viewport, kitVec_t pixel ) {
	const std::vector<editorItem_t> under =
		level->PickFaces( viewport.camera.RayAt( pixel ) );
	if ( under.empty() ) {
		return;
	}
	if ( !texture.CanCopy() ) {
		Say( "Select the face to go on from first" );
		return;
	}

	idEditorSelection next;
	next.Toggle( under.front() );
	texture.AlignTo( EditorSurfaces( *level, next ) );
	Select( next.Items() );
}

void idEditor::DescribeFaceMenu( idKit &ui ) {
	const auto add = [&]( std::string_view label, std::string_view shortcut,
						 bool isPossible, std::function<void()> function ) {
		if ( KitMenuItem( ui, label, { .shortcut = shortcut },
				 { .disabled = !isPossible } ) ) {
			soon.push_back( std::move( function ) );
		}
	};
	add( "Copy the look", "Ctrl+C", texture.CanCopy(),
		[this] { texture.Copy(); } );
	add( "Paste the look", "Ctrl+V", texture.CanPaste(),
		[this] { texture.Paste(); } );
	add( "Align to the last face", "", texture.CanAlign(),
		[this] { texture.Align(); } );
	add( "Select whole brushes", "", true, [this] { SelectFaces( false ); } );
}

void idEditor::DescribeFaceKeys( idKit &ui ) {
	if ( !level || !level->IsOpen() ) {
		return;
	}
	if ( texture.CanCopy() && ui.Shortcut( 'C', KIT_CTRL ) ) {
		texture.Copy();
		Say( "Copied the look of a face" );
	}
	if ( texture.CanPaste() && ui.Shortcut( 'V', KIT_CTRL ) ) {
		texture.Paste();
	}
}
