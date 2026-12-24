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

#include "../idlib/precompiled.h"

#include "Model_lwo.h"

#include <algorithm>
#include <bit>
#include <utility>

/*
======================================================================

    Follows the lwobject sample of the LightWave 6.5 SDK, by Ernie Wright.

    A file is chunks of a type, a size and data, and some of the chunks have
    smaller ones in them. Clips, envelopes, textures and shaders are skipped:
    the engine has materials for that.

======================================================================
*/

// the four letters that name a chunk
static constexpr unsigned int LWO_ID( const char ( &name )[5] ) {
	return (unsigned int)name[0] << 24 | (unsigned int)name[1] << 16
		| (unsigned int)name[2] << 8 | (unsigned int)name[3];
}

[[noreturn]] static void LWO_Error( const char *text ) {
	throw idException( text );
}

/*
======================================================================

    idLWOData

    Reads big endian data, and throws idException instead of going past the
    end of it.

======================================================================
*/

class idLWOData {
public:
	idLWOData( const byte *data, size_t size )
		: pos( data ), end( data + size ) {}

	bool AtEnd() const { return pos == end; }

	size_t NumLeft() const { return end - pos; }
	const byte *Read( size_t size );
	idLWOData ReadChunk( size_t size );
	int ReadU1() { return *Read( 1 ); }
	int ReadU2();
	unsigned int ReadU4();
	int ReadIndex();
	float ReadF4();
	idStr ReadString();

private:
	const byte *pos;
	const byte *end;
};

const byte *idLWOData::Read( size_t size ) {
	if ( size > static_cast<size_t>( end - pos ) ) {
		LWO_Error( "a chunk is cut off" );
	}

	const byte *data = pos;
	pos += size;
	return data;
}

// Chunks have an even size, the byte that makes it so isn't counted
idLWOData idLWOData::ReadChunk( size_t size ) {
	const byte *data = Read( size );

	if ( ( size & 1 ) && !AtEnd() ) {
		Read( 1 );
	}
	return idLWOData( data, size );
}

int idLWOData::ReadU2() {
	const byte *data = Read( 2 );
	return data[0] << 8 | data[1];
}

unsigned int idLWOData::ReadU4() {
	const unsigned int high = ReadU2();
	return high << 16 | ReadU2();
}

// Two bytes, or four when it doesn't fit
int idLWOData::ReadIndex() {
	const int high = ReadU2();
	if ( high < 0xFF00 ) {
		return high;
	}
	return ( high & 0xFF ) << 16 | ReadU2();
}

float idLWOData::ReadF4() {
	const float value = std::bit_cast<float>( ReadU4() );
	return FLOAT_IS_DENORMAL( value ) ? 0.0f : value;
}

// Zero terminated, and padded to an even size
idStr idLWOData::ReadString() {
	const byte *zero = std::find( pos, end, 0 );
	if ( zero == end ) {
		LWO_Error( "a string has no end" );
	}

	const char  *text = reinterpret_cast<const char *>( pos );
	const size_t size = zero - pos + 1;
	Read( size );
	if ( ( size & 1 ) && !AtEnd() ) {
		Read( 1 );
	}
	return idStr( text );
}

/*
======================================================================

    Vector math

======================================================================
*/

static float LWO_Dot( const float a[3], const float b[3] ) {
	return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void LWO_Normalize( float v[3] ) {
	const float r = idMath::Sqrt( LWO_Dot( v, v ) );

	if ( r > 0 ) {
		v[0] /= r;
		v[1] /= r;
		v[2] /= r;
	}
}

/*
======================================================================

    idLWOParser

======================================================================
*/

class idLWOParser {
public:
	// throws idException when the file makes no sense
	std::unique_ptr<lwoModel_t> Parse( const byte *data, size_t size );

private:
	std::unique_ptr<lwoModel_t> model = std::make_unique<lwoModel_t>();
	std::vector<idStr>          tags; // the names polygons call surfaces by

	// the numbers in a chunk count from the last chunk of points, polygons or
	// tags before it
	int firstPoint = 0;
	int firstPolygon = 0;
	int firstTag = 0;

	int NumPoints() const { return static_cast<int>( model->points.size() ); }
	int NumPolygons() const {
		return static_cast<int>( model->polygons.size() );
	}

	// until so many bytes are left
	void ParseObject( idLWOData &file, size_t numAfter );
	void ParseObject5( idLWOData &file, size_t numAfter );

	void ParsePoints( idLWOData chunk );
	void ParseTags( idLWOData chunk );
	void ParsePolygons( idLWOData chunk );
	void ParsePolygons5( idLWOData chunk );
	void ParsePolygonTags( idLWOData chunk );
	void ParseVertexMap( idLWOData chunk, bool perPolygon );
	void ParseSurface( idLWOData chunk );
	void ParseSurface5( idLWOData chunk );

	lwoAttributes_t *FindVertex( int polygon, int point );
	void AddPolygon( int numVertexes, int surface );
	void AddVertex( int point );

	void ResolveSurfaces();
	void CalcPolygonNormals();
	void CalcVertexNormals();
};

void idLWOParser::ParsePoints( idLWOData chunk ) {
	firstPoint = NumPoints();

	while ( !chunk.AtEnd() ) {
		lwoPoint_t &point = model->points.emplace_back();

		for ( float &value : point.pos ) {
			value = std::bit_cast<float>( chunk.ReadU4() );
		}
	}
}

void idLWOParser::ParseTags( idLWOData chunk ) {
	firstTag = static_cast<int>( tags.size() );

	while ( !chunk.AtEnd() ) {
		tags.push_back( chunk.ReadString() );
	}
}

void idLWOParser::AddPolygon( int numVertexes, int surface ) {
	lwoPolygon_t &polygon = model->polygons.emplace_back();

	polygon.firstVertex = static_cast<int>( model->vertexes.size() );
	polygon.numVertexes = numVertexes;
	polygon.surface = surface;
	polygon.smoothGroup = 0;
}

void idLWOParser::AddVertex( int point ) {
	if ( point >= NumPoints() ) {
		LWO_Error( va( "bad point index %i", point ) );
	}
	model->vertexes.emplace_back().point = point;
}

void idLWOParser::ParsePolygons( idLWOData chunk ) {
	firstPolygon = NumPolygons();

	chunk.ReadU4(); // faces, patches and so on
	while ( !chunk.AtEnd() ) {
		// the high bits are flags
		const int numVertexes = chunk.ReadU2() & 0x03FF;

		AddPolygon( numVertexes, 0 );
		for ( int i = 0; i < numVertexes; i++ ) {
			AddVertex( firstPoint + chunk.ReadIndex() );
		}
	}
}

void idLWOParser::ParsePolygons5( idLWOData chunk ) {
	while ( !chunk.AtEnd() ) {
		const int numVertexes = chunk.ReadU2();

		AddPolygon( numVertexes, 0 );
		for ( int i = 0; i < numVertexes; i++ ) {
			AddVertex( firstPoint + chunk.ReadU2() );
		}

		// counted from one, and negative when a number of details follows
		int surface = static_cast<short>( chunk.ReadU2() );
		if ( surface < 0 ) {
			surface = -surface;
			chunk.ReadU2();
		}
		model->polygons.back().surface = surface - 1;
	}
}

void idLWOParser::ParsePolygonTags( idLWOData chunk ) {
	const unsigned int type = chunk.ReadU4();
	if ( type != LWO_ID( "SURF" ) && type != LWO_ID( "SMGP" ) ) {
		return;
	}

	while ( !chunk.AtEnd() ) {
		const int polygon = firstPolygon + chunk.ReadIndex();
		const int tag = chunk.ReadIndex();

		if ( polygon >= NumPolygons() ) {
			LWO_Error( va( "bad polygon index %i", polygon ) );
		}
		if ( type == LWO_ID( "SURF" ) ) {
			model->polygons[polygon].surface = firstTag + tag;
		} else {
			model->polygons[polygon].smoothGroup = tag;
		}
	}
}

/*
=================
idLWOParser::FindVertex

What the vertex of the polygon at this point has, null without such one
=================
*/
lwoAttributes_t *idLWOParser::FindVertex( int polygonNum, int point ) {
	if ( polygonNum >= NumPolygons() ) {
		LWO_Error( va( "bad polygon index %i", polygonNum ) );
	}

	const lwoPolygon_t &polygon = model->polygons[polygonNum];
	for ( int i = 0; i < polygon.numVertexes; i++ ) {
		lwoVertex_t &vertex = model->vertexes[polygon.firstVertex + i];

		if ( vertex.point == point ) {
			return &vertex.attributes;
		}
	}
	return nullptr;
}

/*
=================
idLWOParser::ParseVertexMap

A set of texture coordinates or colors, of points or of single polygons there
=================
*/
void idLWOParser::ParseVertexMap( idLWOData chunk, bool perPolygon ) {
	const unsigned int type = chunk.ReadU4();
	const int          dimension = chunk.ReadU2();

	const bool isTexCoords = type == LWO_ID( "TXUV" ) && dimension >= 2;
	const bool isColors = type == LWO_ID( "RGBA" ) && dimension >= 4;
	if ( !isTexCoords && !isColors ) {
		return;
	}

	chunk.ReadString(); // the name of the map
	while ( !chunk.AtEnd() ) {
		const int point = firstPoint + chunk.ReadIndex();
		if ( point >= NumPoints() ) {
			LWO_Error( va( "bad point index %i", point ) );
		}

		lwoAttributes_t *attributes = perPolygon
			? FindVertex( firstPolygon + chunk.ReadIndex(), point )
			: &model->points[point].attributes;

		idLWOData values = chunk.ReadChunk( dimension * sizeof( float ) );
		if ( isTexCoords ) {
			if ( attributes ) {
				attributes->texCoord =
					static_cast<int>( model->texCoords.size() );
			}

			const float s = values.ReadF4();
			const float t = values.ReadF4();
			model->texCoords.emplace_back( s, t );
		} else if ( attributes ) {
			attributes->hasColor = true;
			for ( float &color : attributes->color ) {
				color = values.ReadF4();
			}
		}
	}
}

void idLWOParser::ParseSurface( idLWOData chunk ) {
	lwoSurface_t &surface = model->surfaces.emplace_back();

	surface.name = chunk.ReadString();
	chunk.ReadString(); // the surface it is made from

	while ( !chunk.AtEnd() ) {
		const unsigned int type = chunk.ReadU4();
		idLWOData          part = chunk.ReadChunk( chunk.ReadU2() );

		if ( type == LWO_ID( "COLR" ) ) {
			for ( int i = 0; i < 3; i++ ) {
				surface.color[i] = part.ReadF4();
			}
		} else if ( type == LWO_ID( "SMAN" ) ) {
			surface.smooth = part.ReadF4();
		}
	}
}

void idLWOParser::ParseSurface5( idLWOData chunk ) {
	lwoSurface_t &surface = model->surfaces.emplace_back();

	surface.name = chunk.ReadString();

	while ( !chunk.AtEnd() ) {
		const unsigned int type = chunk.ReadU4();
		idLWOData          part = chunk.ReadChunk( chunk.ReadU2() );

		if ( type == LWO_ID( "COLR" ) ) {
			for ( int i = 0; i < 3; i++ ) {
				surface.color[i] = part.ReadU1() / 255.0f;
			}
		} else if ( type == LWO_ID( "FLAG" ) ) {
			constexpr int FLAG_SMOOTH = 4;

			if ( part.ReadU2() & FLAG_SMOOTH ) {
				surface.smooth = 1.56207f;
			}
		} else if ( type == LWO_ID( "SMAN" ) ) {
			surface.smooth = part.ReadF4();
		}
	}
}

/*
=================
idLWOParser::ResolveSurfaces

From the tag of a polygon to the surface with this name
=================
*/
void idLWOParser::ResolveSurfaces() {
	std::vector<int> tagSurfaces( tags.size(), -1 );

	for ( lwoPolygon_t &polygon : model->polygons ) {
		const int tag = polygon.surface;
		if ( tag < 0 || tag >= static_cast<int>( tags.size() ) ) {
			LWO_Error( va( "bad surface index %i", tag ) );
		}

		int &surfaceNum = tagSurfaces[tag];
		if ( surfaceNum == -1 ) {
			std::vector<lwoSurface_t> &surfaces = model->surfaces;

			const auto found = std::find_if( surfaces.begin(), surfaces.end(),
				[&]( const lwoSurface_t &s ) { return s.name == tags[tag]; } );
			surfaceNum = static_cast<int>( found - surfaces.begin() );

			// not in the file, it is a plain one
			if ( found == surfaces.end() ) {
				surfaces.emplace_back().name = tags[tag];
			}
		}
		polygon.surface = surfaceNum;
	}
}

/*
=================
idLWOParser::CalcPolygonNormals

From the first, second and last vertex
=================
*/
void idLWOParser::CalcPolygonNormals() {
	for ( lwoPolygon_t &polygon : model->polygons ) {
		std::fill_n( polygon.normal, 3, 0.0f );
		if ( polygon.numVertexes < 3 ) {
			continue;
		}

		auto position = [&]( int vertex ) {
			const int num = polygon.firstVertex + vertex;
			return model->points[model->vertexes[num].point].pos;
		};
		const float *first = position( 0 );
		const float *second = position( 1 );
		const float *last = position( polygon.numVertexes - 1 );

		float v1[3], v2[3];
		for ( int i = 0; i < 3; i++ ) {
			v1[i] = second[i] - first[i];
			v2[i] = last[i] - first[i];
		}

		polygon.normal[0] = v1[1] * v2[2] - v1[2] * v2[1];
		polygon.normal[1] = v1[2] * v2[0] - v1[0] * v2[2];
		polygon.normal[2] = v1[0] * v2[1] - v1[1] * v2[0];
		LWO_Normalize( polygon.normal );
	}
}

/*
=================
idLWOParser::CalcVertexNormals

The sum of the polygons around the point that are smoothed with this one
=================
*/
void idLWOParser::CalcVertexNormals() {
	const std::vector<lwoPolygon_t> &polygons = model->polygons;

	// the polygons around each point, one point after another
	std::vector<int> firstAround( model->points.size() + 1, 0 );
	std::vector<int> around( model->vertexes.size() );

	for ( const lwoVertex_t &vertex : model->vertexes ) {
		firstAround[vertex.point + 1]++;
	}
	for ( size_t i = 1; i < firstAround.size(); i++ ) {
		firstAround[i] += firstAround[i - 1];
	}

	std::vector<int> nextAround = firstAround;
	for ( int i = 0; i < NumPolygons(); i++ ) {
		for ( int j = 0; j < polygons[i].numVertexes; j++ ) {
			const int num = polygons[i].firstVertex + j;
			around[nextAround[model->vertexes[num].point]++] = i;
		}
	}

	for ( int i = 0; i < NumPolygons(); i++ ) {
		const lwoPolygon_t &polygon = polygons[i];
		const float         smooth = model->surfaces[polygon.surface].smooth;

		for ( int j = 0; j < polygon.numVertexes; j++ ) {
			lwoVertex_t &vertex = model->vertexes[polygon.firstVertex + j];

			std::copy_n( polygon.normal, 3, vertex.normal );
			if ( smooth <= 0 ) {
				continue;
			}

			const int last = firstAround[vertex.point + 1];
			for ( int k = firstAround[vertex.point]; k < last; k++ ) {
				const lwoPolygon_t &other = polygons[around[k]];

				if ( around[k] == i
					|| other.smoothGroup != polygon.smoothGroup ) {
					continue;
				}

				const float angle =
					idMath::ACos( LWO_Dot( polygon.normal, other.normal ) );
				if ( angle > smooth ) {
					continue;
				}

				for ( int axis = 0; axis < 3; axis++ ) {
					vertex.normal[axis] += other.normal[axis];
				}
			}
			LWO_Normalize( vertex.normal );
		}
	}
}

/*
=================
idLWOParser::ParseObject

A file of LightWave 6 or later
=================
*/
void idLWOParser::ParseObject( idLWOData &file, size_t numAfter ) {
	int numLayers = 0;

	while ( file.NumLeft() > numAfter ) {
		const unsigned int type = file.ReadU4();
		const idLWOData    chunk = file.ReadChunk( file.ReadU4() );

		if ( type == LWO_ID( "LAYR" ) ) {
			numLayers++;
		} else if ( type == LWO_ID( "TAGS" ) ) {
			ParseTags( chunk );
		} else if ( type == LWO_ID( "SURF" ) ) {
			ParseSurface( chunk );
		}

		// we only ever use the first layer
		if ( numLayers > 1 ) {
			continue;
		}
		if ( type == LWO_ID( "PNTS" ) ) {
			ParsePoints( chunk );
		} else if ( type == LWO_ID( "POLS" ) ) {
			ParsePolygons( chunk );
		} else if ( type == LWO_ID( "PTAG" ) ) {
			ParsePolygonTags( chunk );
		} else if ( type == LWO_ID( "VMAP" ) ) {
			ParseVertexMap( chunk, false );
		} else if ( type == LWO_ID( "VMAD" ) ) {
			ParseVertexMap( chunk, true );
		}
	}
}

/*
=================
idLWOParser::ParseObject5

A file of LightWave 5 or earlier
=================
*/
void idLWOParser::ParseObject5( idLWOData &file, size_t numAfter ) {
	while ( file.NumLeft() > numAfter ) {
		const unsigned int type = file.ReadU4();
		const idLWOData    chunk = file.ReadChunk( file.ReadU4() );

		if ( type == LWO_ID( "PNTS" ) ) {
			ParsePoints( chunk );
		} else if ( type == LWO_ID( "POLS" ) ) {
			ParsePolygons5( chunk );
		} else if ( type == LWO_ID( "SRFS" ) ) {
			ParseTags( chunk );
		} else if ( type == LWO_ID( "SURF" ) ) {
			ParseSurface5( chunk );
		}
	}
}

/*
=================
idLWOParser::Parse
=================
*/
std::unique_ptr<lwoModel_t> idLWOParser::Parse(
	const byte *data, size_t size ) {
	idLWOData file( data, size );

	if ( file.ReadU4() != LWO_ID( "FORM" ) ) {
		LWO_Error( "not a LightWave file" );
	}

	// Only says where the last chunk begins. Some exporters write it too small,
	// so a chunk may end after it, but not after the file
	const size_t formSize = file.ReadU4();
	if ( formSize > file.NumLeft() ) {
		LWO_Error( "the file is cut off" );
	}
	const size_t       numAfter = file.NumLeft() - formSize;
	const unsigned int type = file.ReadU4();
	if ( type == LWO_ID( "LWO2" ) ) {
		ParseObject( file, numAfter );
	} else if ( type == LWO_ID( "LWOB" ) ) {
		ParseObject5( file, numAfter );
	} else {
		LWO_Error( "not a LightWave object" );
	}

	ResolveSurfaces();
	CalcPolygonNormals();
	CalcVertexNormals();

	return std::move( model );
}

/*
=================
LWO_Load
=================
*/
std::unique_ptr<lwoModel_t> LWO_Load( const char *fileName ) {
	byte     *buf;
	ID_TIME_T timeStamp;
	const int length = fileSystem->ReadFile( fileName, &buf, &timeStamp );
	if ( !buf ) {
		return nullptr;
	}

	std::unique_ptr<lwoModel_t> lwo;
	try {
		lwo = idLWOParser().Parse( buf, length );
		lwo->timeStamp = timeStamp;
	} catch ( const idException &e ) {
		common->Warning( "LWO file '%s': %s", fileName, e.error );
	}

	fileSystem->FreeFile( buf );

	return lwo;
}
