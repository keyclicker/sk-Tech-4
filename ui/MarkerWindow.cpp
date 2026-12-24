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

#include <vector>

#include "../idlib/precompiled.h"

// included for image uploading for player stat graph
#include "../renderer/Image.h"

#include "DeviceContext.h"
#include "Window.h"
#include "UserInterfaceLocal.h"
#include "MarkerWindow.h"

void idMarkerWindow::CommonInit() {
	numStats = 0;
	currentTime = -1;
	currentMarker = -1;
	stopTime = -1;
	markerMat = nullptr;
	markerStop = nullptr;
}

idMarkerWindow::idMarkerWindow( idDeviceContext *d, idUserInterfaceLocal *g )
	: idWindow( d, g ) {
	CommonInit();
}

idMarkerWindow::~idMarkerWindow() = default;

bool idMarkerWindow::ParseInternalVar( const char *_name, idParser *src ) {
	if ( idStr::Icmp( _name, "markerMat" ) == 0 ) {
		idStr str;
		ParseString( src, str );
		markerMat = declManager->FindMaterial( str );
		markerMat->SetSort( SS_GUI );
		return true;
	}
	if ( idStr::Icmp( _name, "markerStop" ) == 0 ) {
		idStr str;
		ParseString( src, str );
		markerStop = declManager->FindMaterial( str );
		markerStop->SetSort( SS_GUI );
		return true;
	}
	if ( idStr::Icmp( _name, "markerColor" ) == 0 ) {
		ParseVec4( src, markerColor );
		return true;
	}
	return idWindow::ParseInternalVar( _name, src );
}

const char *idMarkerWindow::HandleEvent(
	const sysEvent_t *event, bool *updateVisuals ) {
	if ( !( event->evType == SE_KEY && event->evValue2 ) ) {
		return "";
	}

	int key = event->evValue;
	if ( event->evValue2 && key == K_MOUSE1 ) {
		gui->GetDesktop()->SetChildWinVarVal( "markerText", "text", "" );
		idRectangle r;
		int         c = markerTimes.Num();
		int         i;
		for ( i = 0; i < c; i++ ) {
			markerData_t &md = markerTimes[i];
			if ( md.rect.Contains( gui->CursorX(), gui->CursorY() ) ) {
				currentMarker = i;
				gui->SetStateInt( "currentMarker", md.time );
				stopTime = md.time;
				gui->GetDesktop()->SetChildWinVarVal( "markerText", "text",
					va( "Marker set at %.2i:%.2i", md.time / 60 / 60,
						( md.time / 60 ) % 60 ) );
				gui->GetDesktop()->SetChildWinVarVal(
					"markerText", "visible", "1" );
				gui->GetDesktop()->SetChildWinVarVal(
					"markerBackground", "matcolor", "1 1 1 1" );
				gui->GetDesktop()->SetChildWinVarVal(
					"markerBackground", "text", "" );
				gui->GetDesktop()->SetChildWinVarVal(
					"markerBackground", "background", md.mat->GetName() );
				break;
			}
		}
		if ( i == c ) {
			// no marker selected;
			currentMarker = -1;
			gui->SetStateInt( "currentMarker", currentTime );
			stopTime = currentTime;
			gui->GetDesktop()->SetChildWinVarVal( "markerText", "text",
				va( "Marker set at %.2i:%.2i", currentTime / 60 / 60,
					( currentTime / 60 ) % 60 ) );
			gui->GetDesktop()->SetChildWinVarVal(
				"markerText", "visible", "1" );
			gui->GetDesktop()->SetChildWinVarVal(
				"markerBackground", "matcolor", "0 0 0 0" );
			gui->GetDesktop()->SetChildWinVarVal(
				"markerBackground", "text", "No Preview" );
		}
		float pct = gui->State().GetFloat( "loadPct" );
		int   len = gui->State().GetInt( "loadLength" );
		if ( stopTime > len * pct ) {
			return "cmdDemoGotoMarker";
		}
	} else if ( key == K_MOUSE2 ) {
		stopTime = -1;
		gui->GetDesktop()->SetChildWinVarVal( "markerText", "text", "" );
		gui->SetStateInt( "currentMarker", -1 );
		return "cmdDemoGotoMarker";
	} else if ( key == K_SPACE ) {
		return "cmdDemoPauseFrame";
	}

	return "";
}

void idMarkerWindow::PostParse() {
	idWindow::PostParse();
}

static const int HEALTH_MAX = 100;
static const int COMBAT_MAX = 100;
static const int RATE_MAX = 125;
static const int STAMINA_MAX = 12;

// the graph in pixels
static const int GRAPH_WIDTH = 512;
static const int GRAPH_HEIGHT = 64;

void idMarkerWindow::Draw( int time, float x, float y ) {
	float       pct;
	idRectangle r = clientRect;
	int         len = gui->State().GetInt( "loadLength" );
	if ( len == 0 ) {
		len = 1;
	}
	if ( numStats > 1 ) {
		int c = markerTimes.Num();
		if ( c > 0 ) {
			for ( int i = 0; i < c; i++ ) {
				markerData_t &md = markerTimes[i];
				if ( md.rect.w == 0 ) {
					md.rect.x = ( r.x + r.w * ( (float)md.time / len ) ) - 8;
					md.rect.y = r.y + r.h - 20;
					md.rect.w = 16;
					md.rect.h = 16;
				}
				dc->DrawMaterial( md.rect.x, md.rect.y, md.rect.w, md.rect.h,
					markerMat, markerColor );
			}
		}
	}

	r.y += 10;
	if ( r.w > 0 && r.Contains( gui->CursorX(), gui->CursorY() ) ) {
		pct = ( gui->CursorX() - r.x ) / r.w;
		currentTime = len * pct;
		r.x = ( gui->CursorX() > r.x + r.w - 40 ) ? gui->CursorX() - 40
												  : gui->CursorX();
		r.y = gui->CursorY() - 15;
		r.w = 40;
		r.h = 20;
		dc->DrawText(
			va( "%.2i:%.2i", currentTime / 60 / 60, ( currentTime / 60 ) % 60 ),
			0.25, 0, idDeviceContext::colorWhite, r, false );
	}

	if ( stopTime >= 0 && markerStop ) {
		r = clientRect;
		r.y += ( r.h - 32 ) / 2;
		pct = (float)stopTime / len;
		r.x += ( r.w * pct ) - 16;
		idVec4 color( 1, 1, 1, 0.65f );
		dc->DrawMaterial( r.x, r.y, 32, 32, markerStop, color );
	}
}

const char *idMarkerWindow::RouteMouseCoords( float xd, float yd ) {
	const char *ret = idWindow::RouteMouseCoords( xd, yd );
	idRectangle r;
	int         i, c = markerTimes.Num();
	int         len = gui->State().GetInt( "loadLength" );
	if ( len == 0 ) {
		len = 1;
	}
	for ( i = 0; i < c; i++ ) {
		markerData_t &md = markerTimes[i];
		if ( md.rect.Contains( gui->CursorX(), gui->CursorY() ) ) {
			gui->GetDesktop()->SetChildWinVarVal(
				"markerBackground", "background", md.mat->GetName() );
			gui->GetDesktop()->SetChildWinVarVal(
				"markerBackground", "matcolor", "1 1 1 1" );
			gui->GetDesktop()->SetChildWinVarVal(
				"markerBackground", "text", "" );
			break;
		}
	}

	if ( i >= c ) {
		if ( currentMarker == -1 ) {
			gui->GetDesktop()->SetChildWinVarVal(
				"markerBackground", "matcolor", "0 0 0 0" );
			gui->GetDesktop()->SetChildWinVarVal(
				"markerBackground", "text", "No Preview" );
		} else {
			markerData_t &md = markerTimes[currentMarker];
			gui->GetDesktop()->SetChildWinVarVal(
				"markerBackground", "background", md.mat->GetName() );
			gui->GetDesktop()->SetChildWinVarVal(
				"markerBackground", "matcolor", "1 1 1 1" );
			gui->GetDesktop()->SetChildWinVarVal(
				"markerBackground", "text", "" );
		}
	}
	return ret;
}

/*
================
Point
================
*/
static void Point( int x, int y, std::vector<dword> &image, dword color ) {
	if ( x < 0 || x >= GRAPH_WIDTH || y < 0 || y >= GRAPH_HEIGHT ) {
		common->Warning( "Out of bounds on point %i : %i", x, y );
		return;
	}
	image[( GRAPH_HEIGHT - 1 - y ) * GRAPH_WIDTH + x] = color;
}

/*
================
Line
================
*/
static void Line(
	int x1, int y1, int x2, int y2, std::vector<dword> &image, dword color ) {
	int deltax = abs( x2 - x1 );
	int deltay = abs( y2 - y1 );
	int incx = ( x1 > x2 ) ? -1 : 1;
	int incy = ( y1 > y2 ) ? -1 : 1;
	int right, up, dir;

	if ( deltax > deltay ) {
		right = deltay * 2;
		up = right - deltax * 2;
		dir = right - deltax;
		while ( deltax-- >= 0 ) {
			Point( x1, y1, image, color );
			x1 += incx;
			y1 += ( dir > 0 ) ? incy : 0;
			dir += ( dir > 0 ) ? up : right;
		}
	} else {
		right = deltax * 2;
		up = right - deltay * 2;
		dir = right - deltay;
		while ( deltay-- >= 0 ) {
			Point( x1, y1, image, color );
			x1 += ( dir > 0 ) ? incx : 0;
			y1 += incy;
			dir += ( dir > 0 ) ? up : right;
		}
	}
}

/*
================
idMarkerWindow::ReadStats
================
*/
void idMarkerWindow::ReadStats() {
	numStats = 0;

	idFile *file = fileSystem->OpenFileRead( statData );
	if ( !file ) {
		return;
	}

	int numSaved = 0;
	file->ReadInt( numSaved );
	numSaved = idMath::ClampInt( 0, MAX_LOGGED_STATS, numSaved );

	// a file may be cut off
	const int size = static_cast<int>( sizeof( loggedStats[0] ) );
	numStats = file->Read( loggedStats, numSaved * size ) / size;
	fileSystem->CloseFile( file );

	const auto clamp = []( short &value, int highest ) {
		value = static_cast<short>( idMath::ClampInt( 0, highest, value ) );
	};

	for ( int i = 0; i < numStats; i++ ) {
		clamp( loggedStats[i].health, HEALTH_MAX );
		clamp( loggedStats[i].heartRate, RATE_MAX );
		clamp( loggedStats[i].stamina, STAMINA_MAX );
		clamp( loggedStats[i].combat, COMBAT_MAX );
	}
}

/*
================
idMarkerWindow::DrawGraph
================
*/
void idMarkerWindow::DrawGraph() {
	const shaderStage_t *stage = background->GetStage( 0 );
	if ( !stage || !stage->texture.image ) {
		return;
	}

	std::vector<dword> image( GRAPH_WIDTH * GRAPH_HEIGHT );

	const float step = ( GRAPH_WIDTH - 1.0f ) / ( numStats - 1 );
	const float top = GRAPH_HEIGHT - 1;

	for ( int i = 0; i < numStats - 1; i++ ) {
		const logStats_t &from = loggedStats[i];
		const logStats_t &to = loggedStats[i + 1];

		const auto line = [&]( int y1, int y2, float scale, dword color ) {
			Line( i * step, y1 * scale, ( i + 1 ) * step, y2 * scale, image,
				color );
		};

		line( from.health, to.health, top / HEALTH_MAX, 0xff0000ff );
		line( from.heartRate, to.heartRate, top / RATE_MAX, 0xff00ff00 );

		// stamina not quite as high on graph so health does not get obscured
		// with both at 100%
		line( from.stamina, to.stamina, ( top - 1 ) / STAMINA_MAX, 0xffff0000 );
		line( from.combat, to.combat, top / COMBAT_MAX, 0xff00ffff );
	}

	stage->texture.image->UploadScratch(
		reinterpret_cast<byte *>( image.data() ), GRAPH_WIDTH, GRAPH_HEIGHT );
}

/*
================
idMarkerWindow::Activate
================
*/
void idMarkerWindow::Activate( bool activate, idStr &act ) {
	idWindow::Activate( activate, act );
	if ( !activate ) {
		return;
	}

	gui->GetDesktop()->SetChildWinVarVal( "markerText", "text", "" );
	markerTimes.Clear();
	currentMarker = -1;
	currentTime = -1;
	stopTime = -1;
	numStats = 0;

	statData = gui->State().GetString( "statData" );
	if ( statData.Length() ) {
		ReadStats();
	}

	if ( numStats > 1 && background ) {
		idStr markerPath = statData;
		markerPath.StripFilename();

		idFileList *markers =
			fileSystem->ListFiles( markerPath, ".tga", false, true );

		for ( int i = 0; i < markers->GetNumFiles(); i++ ) {
			idStr        name = markers->GetFile( i );
			markerData_t marker;

			marker.mat = declManager->FindMaterial( name );
			marker.mat->SetSort( SS_GUI );
			name.StripPath();
			name.StripFileExtension();
			marker.time = atoi( name );
			markerTimes.Append( marker );
		}
		fileSystem->FreeFileList( markers );

		DrawGraph();
	}
}

void idMarkerWindow::MouseExit() {
	idWindow::MouseExit();
}

void idMarkerWindow::MouseEnter() {
	idWindow::MouseEnter();
}
