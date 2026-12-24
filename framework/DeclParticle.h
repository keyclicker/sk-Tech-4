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

    Particle systems

    Nothing is simulated: where a particle is follows from its number, its
    age and a random seed, so any moment can be drawn without the ones
    before.

==============================================================================
*/

// A value that changes over the life of a particle, from one number to another
// or along a table.
class idParticleParm {
public:
	idParticleParm() {
		table = nullptr;
		from = to = 0.0f;
	}

	const idDeclTable *table;
	float              from;
	float              to;

	float Eval( float frac, idRandom &rand ) const;
	float Integrate( float frac, idRandom &rand ) const;
};

enum prtDistribution_t {
	PDIST_RECT,     // ( sizeX sizeY sizeZ )
	PDIST_CYLINDER, // ( sizeX sizeY sizeZ )
	PDIST_SPHERE    // ( sizeX sizeY sizeZ ringFraction )
	             // a ringFraction of zero allows the entire sphere, 0.9 would
	             // only allow the outer 10% of the sphere
};

enum prtDirection_t {
	PDIR_CONE, // parm0 is the solid cone angle

	// direction is relative to offset from origin, parm0 is an upward bias
	PDIR_OUTWARD
};

enum prtCustomPth_t {
	PPATH_STANDARD,
	PPATH_HELIX, // ( sizeX sizeY sizeZ radialSpeed climbSpeed )
	PPATH_FLIES,
	PPATH_ORBIT,
	PPATH_DRIP
};

enum prtOrientation_t {
	POR_VIEW,
	POR_AIMED, // angle and aspect are disregarded
	POR_X,
	POR_Y,
	POR_Z
};

struct renderEntity_t;
struct renderView_t;

// What is known of one particle while its quads are made.
struct particleGen_t {
	const renderEntity_t *renderEnt; // for shaderParms, etc
	const renderView_t   *renderView;
	int                   index; // particle number in the system
	float                 frac;  // 0.0 to 1.0
	idRandom              random;

	// dynamic smoke particles can have individual origins and axis
	idVec3 origin;
	idMat3 axis;

	float age; // in seconds, calculated as fraction * stage->particleLife

	// needed so aimed particles can reset the random for another origin
	// calculation
	idRandom originalRandom;

	// set by ParticleTexCoords, used to make the cross faded version
	float animationFrameFrac;
};

// A stream of particles of one kind. Those of a cycle are spawned one after the
// other, and again when particleLife and deadTime are over.
class idParticleStage {
public:
	idParticleStage();
	virtual ~idParticleStage() = default;

	void Default();

	// includes trails and cross faded animations
	virtual int NumQuadsPerParticle() const;
	// returns the number of verts created, which will range from 0 to
	// 4*NumQuadsPerParticle()
	virtual int CreateParticle( particleGen_t *g, idDrawVert *verts ) const;

	void ParticleOrigin( particleGen_t *g, idVec3 &origin ) const;
	int ParticleVerts(
		particleGen_t *g, const idVec3 origin, idDrawVert *verts ) const;
	void ParticleTexCoords( particleGen_t *g, idDrawVert *verts ) const;
	void ParticleColors( particleGen_t *g, idDrawVert *verts ) const;

	const char *GetCustomPathName();
	const char *GetCustomPathDesc();
	int NumCustomPathParms();
	void SetCustomPathType( const char *p );
	void operator=( const idParticleStage &src );

	//------------------------------

	const idMaterial *material;

	// total number of particles, although some may be invisible at a given time
	int totalParticles;

	// allows things to oneShot ( 1 cycle ) or run for a set number of cycles
	// on a per stage basis
	float cycles;

	int cycleMsec; // ( particleLife + deadTime ) in msec

	// 0.0 = all come out at first instant, 1.0 = evenly spaced over cycle time
	float spawnBunching;
	float particleLife; // total seconds of life for each particle

	// time offset from system start for the first particle to spawn
	float timeOffset;
	float deadTime; // time after particleLife before respawning

	//-------------------------------	// standard path parms

	prtDistribution_t distributionType;
	float             distributionParms[4];

	prtDirection_t directionType;
	float          directionParms[4];

	idParticleParm speed;
	float          gravity;      // can be negative to float up
	bool           worldGravity; // apply gravity in world space

	// randomly orient the quad on emission ( defaults to true )
	bool randomDistribution;

	// force color from render entity ( fadeColor is still valid )
	bool entityColor;

	//------------------------------	// custom path will completely replace
	// the standard path calculations

	// use custom C code routines for determining the origin
	prtCustomPth_t customPathType;
	float          customPathParms[8];

	//--------------------------------

	// offset from origin to spawn all particles, also applies to customPath
	idVec3 offset;

	// if > 1, subdivide the texture S axis into frames and crossfade
	int   animationFrames;
	float animationRate; // frames per second

	float initialAngle; // in degrees, random angle is used if zero ( default )

	// half the particles will have negative rotation speeds
	idParticleParm rotationSpeed;

	prtOrientation_t orientation; // view, aimed, or axis fixed
	float            orientationParms[4];

	idParticleParm size;
	idParticleParm aspect; // greater than 1 makes the T axis longer

	idVec4 color;

	// either 0 0 0 0 for additive, or 1 1 1 0 for blended materials
	idVec4 fadeColor;

	// in 0.0 to 1.0 range
	float fadeInFraction;

	// in 0.0 to 1.0 range
	float fadeOutFraction;

	// in 0.0 to 1.0 range, causes later index smokes to be more faded
	float fadeIndexFraction;

	bool hidden; // for editor use
	//-----------------------------------

	float boundsExpansion; // user tweak to fix poorly calculated bounds

	idBounds bounds; // derived
};

// A particle system, which is a list of stages. It is used as a model,
// "name.prt".
class idDeclParticle : public idDecl {
public:
	size_t Size() const override;
	const char *DefaultDefinition() const override;
	bool Parse( const char *text, const int textLength ) override;
	void FreeData() override;

	bool Save( const char *fileName = nullptr );

	idList<idParticleStage *> stages;
	idBounds                  bounds;
	float                     depthHack;

private:
	bool RebuildTextSource();
	void GetStageBounds( idParticleStage *stage );
	idParticleStage *ParseParticleStage( idLexer &src );
	void ParseParms( idLexer &src, float *parms, int maxParms );
	void ParseParametric( idLexer &src, idParticleParm *parm );
	void WriteStage( idFile *f, idParticleStage *stage );
	void WriteParticleParm( idFile *f, idParticleParm *parm, const char *name );
};
