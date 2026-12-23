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

// 64-bit and portability fixes from dhewm3, https://github.com/dhewm/dhewm3

#include "../idlib/precompiled.h"
#pragma hdrstop

#include "tr_local.h"
#include "simplex.h" // line font definition

/*

  The debug lines, text and polygons that the game and the renderer ask for.
  They are kept here until their time is over, the backend draws them.

*/

debugLine_t rb_debugLines[MAX_DEBUG_LINES];
int         rb_numDebugLines = 0;
static int  rb_debugLineTime = 0;

debugText_t rb_debugText[MAX_DEBUG_TEXT];
int         rb_numDebugText = 0;
static int  rb_debugTextTime = 0;

debugPolygon_t rb_debugPolygons[MAX_DEBUG_POLYGONS];
int            rb_numDebugPolygons = 0;
static int     rb_debugPolygonTime = 0;

/*
================
RB_ClearDebugText
================
*/
void RB_ClearDebugText( int time ) {
	int          i;
	int          num;
	debugText_t *text;

	rb_debugTextTime = time;

	if ( !time ) {
		// free up our strings
		text = rb_debugText;
		for ( i = 0; i < MAX_DEBUG_TEXT; i++, text++ ) {
			text->text.Clear();
		}
		rb_numDebugText = 0;
		return;
	}

	// copy any text that still needs to be drawn
	num = 0;
	text = rb_debugText;
	for ( i = 0; i < rb_numDebugText; i++, text++ ) {
		if ( text->lifeTime > time ) {
			if ( num != i ) {
				rb_debugText[num] = *text;
			}
			num++;
		}
	}
	rb_numDebugText = num;
}

/*
================
RB_AddDebugText
================
*/
void RB_AddDebugText( const char *text, const idVec3 &origin, float scale,
	const idVec4 &color, const idMat3 &viewAxis, const int align,
	const int lifetime, const bool depthTest ) {
	debugText_t *debugText;

	if ( rb_numDebugText < MAX_DEBUG_TEXT ) {
		debugText = &rb_debugText[rb_numDebugText++];
		debugText->text = text;
		debugText->origin = origin;
		debugText->scale = scale;
		debugText->color = color;
		debugText->viewAxis = viewAxis;
		debugText->align = align;
		debugText->lifeTime = rb_debugTextTime + lifetime;
		debugText->depthTest = depthTest;
	}
}

/*
================
RB_DrawTextLength

  returns the length of the given text
================
*/
float RB_DrawTextLength( const char *text, float scale, int len ) {
	int   i, num, index, charIndex;
	float spacing, textLen = 0.0f;

	if ( text && *text ) {
		if ( !len ) {
			len = strlen( text );
		}
		for ( i = 0; i < len; i++ ) {
			charIndex = text[i] - 32;
			if ( charIndex < 0 || charIndex > NUM_SIMPLEX_CHARS ) {
				continue;
			}
			num = simplex[charIndex][0] * 2;
			spacing = simplex[charIndex][1];
			index = 2;

			while ( index - 2 < num ) {
				if ( simplex[charIndex][index] < 0 ) {
					index++;
					continue;
				}
				index += 2;
				if ( simplex[charIndex][index] < 0 ) {
					index++;
					continue;
				}
			}
			textLen += spacing * scale;
		}
	}
	return textLen;
}

/*
================
RB_GetTextLines

  two points for each stroke of the text
  oriented on the viewaxis
  align can be 0-left, 1-center (default), 2-right
================
*/
void RB_GetTextLines( const char *text, const idVec3 &origin, float scale,
	const idMat3 &viewAxis, const int align, idList<idVec3> &points ) {
	int    i, j, len, num, index, charIndex, line;
	float  textLen = 0.0f, spacing;
	idVec3 org, p1, p2;

	if ( text && *text ) {
		if ( text[0] == '\n' ) {
			line = 1;
		} else {
			line = 0;
		}

		org.Zero();
		len = strlen( text );
		for ( i = 0; i < len; i++ ) {
			if ( i == 0 || text[i] == '\n' ) {
				org = origin - viewAxis[2] * ( line * 36.0f * scale );
				if ( align != 0 ) {
					for ( j = 1; i + j <= len; j++ ) {
						if ( i + j == len || text[i + j] == '\n' ) {
							textLen = RB_DrawTextLength( text + i, scale, j );
							break;
						}
					}
					if ( align == 2 ) {
						// right
						org += viewAxis[1] * textLen;
					} else {
						// center
						org += viewAxis[1] * ( textLen * 0.5f );
					}
				}
				line++;
			}

			charIndex = text[i] - 32;
			if ( charIndex < 0 || charIndex >= NUM_SIMPLEX_CHARS ) {
				continue;
			}
			num = simplex[charIndex][0] * 2;
			spacing = simplex[charIndex][1];
			index = 2;

			while ( index - 2 < num ) {
				if ( simplex[charIndex][index] < 0 ) {
					index++;
					continue;
				}
				p1 = org + scale * simplex[charIndex][index] * -viewAxis[1]
					+ scale * simplex[charIndex][index + 1] * viewAxis[2];
				index += 2;
				if ( simplex[charIndex][index] < 0 ) {
					index++;
					continue;
				}
				p2 = org + scale * simplex[charIndex][index] * -viewAxis[1]
					+ scale * simplex[charIndex][index + 1] * viewAxis[2];

				points.Append( p1 );
				points.Append( p2 );
			}
			org -= viewAxis[1] * ( spacing * scale );
		}
	}
}

/*
================
RB_ClearDebugLines
================
*/
void RB_ClearDebugLines( int time ) {
	int          i;
	int          num;
	debugLine_t *line;

	rb_debugLineTime = time;

	if ( !time ) {
		rb_numDebugLines = 0;
		return;
	}

	// copy any lines that still need to be drawn
	num = 0;
	line = rb_debugLines;
	for ( i = 0; i < rb_numDebugLines; i++, line++ ) {
		if ( line->lifeTime > time ) {
			if ( num != i ) {
				rb_debugLines[num] = *line;
			}
			num++;
		}
	}
	rb_numDebugLines = num;
}

/*
================
RB_AddDebugLine
================
*/
void RB_AddDebugLine( const idVec4 &color, const idVec3 &start,
	const idVec3 &end, const int lifeTime, const bool depthTest ) {
	debugLine_t *line;

	if ( rb_numDebugLines < MAX_DEBUG_LINES ) {
		line = &rb_debugLines[rb_numDebugLines++];
		line->rgb = color;
		line->start = start;
		line->end = end;
		line->depthTest = depthTest;
		line->lifeTime = rb_debugLineTime + lifeTime;
	}
}

/*
================
RB_ClearDebugPolygons
================
*/
void RB_ClearDebugPolygons( int time ) {
	int             i;
	int             num;
	debugPolygon_t *poly;

	rb_debugPolygonTime = time;

	if ( !time ) {
		rb_numDebugPolygons = 0;
		return;
	}

	// copy any polygons that still need to be drawn
	num = 0;

	poly = rb_debugPolygons;
	for ( i = 0; i < rb_numDebugPolygons; i++, poly++ ) {
		if ( poly->lifeTime > time ) {
			if ( num != i ) {
				rb_debugPolygons[num] = *poly;
			}
			num++;
		}
	}
	rb_numDebugPolygons = num;
}

/*
================
RB_AddDebugPolygon
================
*/
void RB_AddDebugPolygon( const idVec4 &color, const idWinding &winding,
	const int lifeTime, const bool depthTest ) {
	debugPolygon_t *poly;

	if ( rb_numDebugPolygons < MAX_DEBUG_POLYGONS ) {
		poly = &rb_debugPolygons[rb_numDebugPolygons++];
		poly->rgb = color;
		poly->winding = winding;
		poly->depthTest = depthTest;
		poly->lifeTime = rb_debugPolygonTime + lifeTime;
	}
}

/*
=================
RB_ShutdownDebugTools
=================
*/
void RB_ShutdownDebugTools( void ) {
	for ( int i = 0; i < MAX_DEBUG_POLYGONS; i++ ) {
		rb_debugPolygons[i].winding.Clear();
	}
}
