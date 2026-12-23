/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code (?Doom 3 Source Code?).

Doom 3 Source Code is free software: you can redistribute it and/or modify
it under the terms of the GNU General Public License as published by
the Free Software Foundation, either version 3 of the License, or
(at your option) any later version.

Doom 3 Source Code is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Doom 3 Source Code.  If not, see <http://www.gnu.org/licenses/>.

In addition, the Doom 3 Source Code is also subject to certain additional terms.
You should have received a copy of these additional terms immediately following
the terms and conditions of the GNU General Public License which accompanied the
Doom 3 Source Code.  If not, please request a copy in writing from id Software
at the address below.

If you have questions concerning this license or the applicable additional
terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite
120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#include "../../../idlib/precompiled.h"

#include "dmap.h"

#define PSIDE_FRONT 1
#define PSIDE_BACK  2

/*
================
FreeBrush
================
*/
void FreeBrush( uBrush_t *brush ) {
	for ( side_t &side : brush->sides ) {
		delete side.winding;
		delete side.visibleHull;
	}

	delete brush;
}

/*
================
FreeBrushList
================
*/
void FreeBrushList( uBrush_t *brushes ) {
	uBrush_t *next;

	for ( ; brushes; brushes = next ) {
		next = brushes->next;

		FreeBrush( brushes );
	}
}

/*
==================
CopyBrush

Duplicates the brush, the sides, and the windings
==================
*/
uBrush_t *CopyBrush( const uBrush_t *brush ) {
	uBrush_t *newbrush = new uBrush_t( *brush );

	for ( side_t &side : newbrush->sides ) {
		if ( side.winding ) {
			side.winding = side.winding->Copy();
		}
	}

	return newbrush;
}

/*
==================
BoundBrush

Sets the mins/maxs based on the windings
returns false if the brush doesn't enclose a valid volume
==================
*/
bool BoundBrush( uBrush_t *brush ) {
	int        i, j;
	idWinding *w;

	brush->bounds.Clear();
	for ( i = 0; i < brush->sides.Num(); i++ ) {
		w = brush->sides[i].winding;
		if ( !w ) {
			continue;
		}
		for ( j = 0; j < w->GetNumPoints(); j++ ) {
			brush->bounds.AddPoint( ( *w )[j].ToVec3() );
		}
	}

	for ( i = 0; i < 3; i++ ) {
		if ( brush->bounds[0][i] < MIN_WORLD_COORD
			|| brush->bounds[1][i] > MAX_WORLD_COORD
			|| brush->bounds[0][i] >= brush->bounds[1][i] ) {
			return false;
		}
	}

	return true;
}

/*
==================
CreateBrushWindings

makes basewindigs for sides and mins / maxs for the brush
returns false if the brush doesn't enclose a valid volume
==================
*/
bool CreateBrushWindings( uBrush_t *brush ) {
	int        i, j;
	idWinding *w;
	idPlane   *plane;
	side_t    *side;

	for ( i = 0; i < brush->sides.Num(); i++ ) {
		side = &brush->sides[i];
		plane = &dmapGlobals.mapPlanes[side->planenum];
		w = new idWinding( *plane );
		for ( j = 0; j < brush->sides.Num() && w; j++ ) {
			if ( i == j ) {
				continue;
			}
			if ( brush->sides[j].planenum
				== ( brush->sides[i].planenum ^ 1 ) ) {
				continue; // back side clipaway
			}
			plane = &dmapGlobals.mapPlanes[brush->sides[j].planenum ^ 1];
			w = w->Clip( *plane, 0 );
		}

		delete side->winding;

		side->winding = w;
	}

	return BoundBrush( brush );
}

/*
==================
BrushVolume

==================
*/
static float BrushVolume( uBrush_t *brush ) {
	int        i;
	idWinding *w;
	idVec3     corner;
	float      d, area, volume;
	idPlane   *plane;

	if ( !brush ) {
		return 0;
	}

	// grab the first valid point as the corner

	w = nullptr;
	for ( i = 0; i < brush->sides.Num(); i++ ) {
		w = brush->sides[i].winding;
		if ( w ) {
			break;
		}
	}
	if ( !w ) {
		return 0;
	}
	VectorCopy( ( *w )[0], corner );

	// make tetrahedrons to all other faces

	volume = 0;
	for ( ; i < brush->sides.Num(); i++ ) {
		w = brush->sides[i].winding;
		if ( !w ) {
			continue;
		}
		plane = &dmapGlobals.mapPlanes[brush->sides[i].planenum];
		d = -plane->Distance( corner );
		area = w->GetArea();
		volume += d * area;
	}

	volume /= 3;
	return volume;
}

//============================================================================

/*
====================
FilterBrushIntoTree_r

====================
*/
static int FilterBrushIntoTree_r( uBrush_t *b, node_t *node ) {
	uBrush_t *front, *back;
	int       c;

	if ( !b ) {
		return 0;
	}

	// add it to the leaf list
	if ( node->planenum == PLANENUM_LEAF ) {
		b->next = node->brushlist;
		node->brushlist = b;

		// classify the leaf by the structural brush
		if ( b->opaque ) {
			node->opaque = true;
		}

		return 1;
	}

	// split it by the node plane
	SplitBrush( b, node->planenum, &front, &back );
	FreeBrush( b );

	c = 0;
	c += FilterBrushIntoTree_r( front, node->children[0] );
	c += FilterBrushIntoTree_r( back, node->children[1] );

	return c;
}

/*
=====================
FilterBrushesIntoTree

Mark the leafs as opaque and areaportals and put brush
fragments in each leaf so portal surfaces can be matched
to materials
=====================
*/
void FilterBrushesIntoTree( uEntity_t *e ) {
	primitive_t *prim;
	uBrush_t    *b, *newb;
	int          r;
	int          c_unique, c_clusters;

	common->Printf( "----- FilterBrushesIntoTree -----\n" );

	c_unique = 0;
	c_clusters = 0;
	for ( prim = e->primitives; prim; prim = prim->next ) {
		b = prim->brush;
		if ( !b ) {
			continue;
		}
		c_unique++;
		newb = CopyBrush( b );
		r = FilterBrushIntoTree_r( newb, e->tree->headnode );
		c_clusters += r;
	}

	common->Printf( "%5i total brushes\n", c_unique );
	common->Printf( "%5i cluster references\n", c_clusters );
}

/*
================
AllocTree
================
*/
tree_t *AllocTree() {
	tree_t *tree = new tree_t();

	tree->bounds.Clear();

	return tree;
}

/*
================
AllocNode
================
*/
node_t *AllocNode() {
	return new node_t();
}

//============================================================

/*
==================
BrushMostlyOnSide

==================
*/
static int BrushMostlyOnSide( uBrush_t *brush, idPlane &plane ) {
	int        i, j;
	idWinding *w;
	float      d, max;
	int        side;

	max = 0;
	side = PSIDE_FRONT;
	for ( i = 0; i < brush->sides.Num(); i++ ) {
		w = brush->sides[i].winding;
		if ( !w ) {
			continue;
		}
		for ( j = 0; j < w->GetNumPoints(); j++ ) {
			d = plane.Distance( ( *w )[j].ToVec3() );
			if ( d > max ) {
				max = d;
				side = PSIDE_FRONT;
			}
			if ( -d > max ) {
				max = -d;
				side = PSIDE_BACK;
			}
		}
	}
	return side;
}

/*
================
SplitBrush

Generates two new brushes, leaving the original
unchanged
================
*/
void SplitBrush(
	uBrush_t *brush, int planenum, uBrush_t **front, uBrush_t **back ) {
	uBrush_t  *b[2];
	int        i, j;
	idWinding *w, *cw[2], *midwinding;
	side_t    *s, *cs;
	float      d, d_front, d_back;

	*front = *back = nullptr;
	idPlane &plane = dmapGlobals.mapPlanes[planenum];

	// check all points
	d_front = d_back = 0;
	for ( i = 0; i < brush->sides.Num(); i++ ) {
		w = brush->sides[i].winding;
		if ( !w ) {
			continue;
		}
		for ( j = 0; j < w->GetNumPoints(); j++ ) {
			d = plane.Distance( ( *w )[j].ToVec3() );
			if ( d > 0 && d > d_front ) {
				d_front = d;
			}
			if ( d < 0 && d < d_back ) {
				d_back = d;
			}
		}
	}
	if ( d_front < 0.1 ) { // only on back
		*back = CopyBrush( brush );
		return;
	}
	if ( d_back > -0.1 ) { // only on front
		*front = CopyBrush( brush );
		return;
	}

	// create a new winding from the split plane

	w = new idWinding( plane );
	for ( i = 0; i < brush->sides.Num() && w; i++ ) {
		idPlane &plane2 = dmapGlobals.mapPlanes[brush->sides[i].planenum ^ 1];
		w = w->Clip( plane2, 0 );
	}

	if ( !w || w->IsTiny() ) {
		// the brush isn't really split
		int side;

		side = BrushMostlyOnSide( brush, plane );
		if ( side == PSIDE_FRONT ) {
			*front = CopyBrush( brush );
		}
		if ( side == PSIDE_BACK ) {
			*back = CopyBrush( brush );
		}
		delete w;
		return;
	}

	if ( w->IsHuge() ) {
		common->Printf( "WARNING: huge winding\n" );
	}

	midwinding = w;

	// split it for real

	for ( i = 0; i < 2; i++ ) {
		b[i] = new uBrush_t( *brush );
		b[i]->next = nullptr;

		// one more than the brush had, for the split plane
		b[i]->sides.Clear();
		b[i]->sides.Resize( brush->sides.Num() + 1 );
	}

	// split all the current windings

	for ( i = 0; i < brush->sides.Num(); i++ ) {
		s = &brush->sides[i];
		w = s->winding;
		if ( !w ) {
			continue;
		}
		w->Split( plane, 0, &cw[0], &cw[1] );
		for ( j = 0; j < 2; j++ ) {
			if ( !cw[j] ) {
				continue;
			}
			cs = &b[j]->sides.Alloc();
			*cs = *s;
			cs->winding = cw[j];

			// it stays with the brush that was split
			cs->visibleHull = nullptr;
		}
	}

	// see if we have valid polygons on both sides

	for ( i = 0; i < 2; i++ ) {
		if ( !BoundBrush( b[i] ) ) {
			break;
		}

		if ( b[i]->sides.Num() < 3 ) {
			FreeBrush( b[i] );
			b[i] = nullptr;
		}
	}

	if ( !( b[0] && b[1] ) ) {
		if ( !b[0] && !b[1] ) {
			common->Printf( "split removed brush\n" );
		} else {
			common->Printf( "split not on both sides\n" );
		}
		if ( b[0] ) {
			FreeBrush( b[0] );
			*front = CopyBrush( brush );
		}
		if ( b[1] ) {
			FreeBrush( b[1] );
			*back = CopyBrush( brush );
		}
		delete midwinding;
		return;
	}

	// add the midwinding to both sides
	for ( i = 0; i < 2; i++ ) {
		cs = &b[i]->sides.Alloc();
		*cs = side_t();
		cs->planenum = planenum ^ i ^ 1;
		if ( i == 0 ) {
			cs->winding = midwinding->Copy();
		} else {
			cs->winding = midwinding;
		}
	}

	// a tiny volume isn't worth keeping
	for ( i = 0; i < 2; i++ ) {
		if ( BrushVolume( b[i] ) < 1.0 ) {
			FreeBrush( b[i] );
			b[i] = nullptr;
		}
	}

	*front = b[0];
	*back = b[1];
}
