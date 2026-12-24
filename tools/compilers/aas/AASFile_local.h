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

#pragma once

/*
==============================================================================

    AAS File Local

    Implements idAASFile, reads and writes it. The parts of the compiler are
    friends and fill it.

==============================================================================
*/

class idAASFileLocal : public idAASFile {
	friend class idAASBuild;
	friend class idAASReach;
	friend class idAASCluster;

public:
	idAASFileLocal();
	~idAASFileLocal() override;

	idVec3 EdgeCenter( int edgeNum ) const override;
	idVec3 FaceCenter( int faceNum ) const override;
	idVec3 AreaCenter( int areaNum ) const override;

	idBounds EdgeBounds( int edgeNum ) const override;
	idBounds FaceBounds( int faceNum ) const override;
	idBounds AreaBounds( int areaNum ) const override;

	int PointAreaNum( const idVec3 &origin ) const override;
	int PointReachableAreaNum( const idVec3 &origin,
		const idBounds &searchBounds, const int areaFlags,
		const int excludeTravelFlags ) const override;
	int BoundsReachableAreaNum( const idBounds &bounds, const int areaFlags,
		const int excludeTravelFlags ) const override;
	void PushPointIntoAreaNum( int areaNum, idVec3 &point ) const override;
	bool Trace( aasTrace_t &trace, const idVec3 &start,
		const idVec3 &end ) const override;
	void PrintInfo() const override;

	bool Load( const idStr &fileName, unsigned int mapFileCRC );
	bool Write( const idStr &fileName, unsigned int mapFileCRC );

	int MemorySize() const;
	void ReportRoutingEfficiency() const;
	void Optimize();
	void LinkReversedReachability();
	void FinishAreas();

	void Clear();
	void DeleteReachabilities();
	void DeleteClusters();

private:
	bool ParseIndex( idLexer &src, idList<aasIndex_t> &indexes );
	bool ParsePlanes( idLexer &src );
	bool ParseVertices( idLexer &src );
	bool ParseEdges( idLexer &src );
	bool ParseFaces( idLexer &src );
	bool ParseReachabilities( idLexer &src, int areaNum );
	bool ParseAreas( idLexer &src );
	bool ParseNodes( idLexer &src );
	bool ParsePortals( idLexer &src );
	bool ParseClusters( idLexer &src );

	int BoundsReachableAreaNum_r( int nodeNum, const idBounds &bounds,
		const int areaFlags, const int excludeTravelFlags ) const;
	void MaxTreeDepth_r( int nodeNum, int &depth, int &maxDepth ) const;
	int MaxTreeDepth() const;
	int AreaContentsTravelFlags( int areaNum ) const;
	idVec3 AreaReachableGoal( int areaNum ) const;
	int NumReachabilities() const;
};
