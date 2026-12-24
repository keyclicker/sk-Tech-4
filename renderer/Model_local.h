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

#pragma once

/*
==============================================================================

    Static model

    A list of surfaces: a map area, a model file that doesn't move, or what a
    dynamic model makes for one entity and view. The other models derive from it
    for its name and bounds, most of them have no surfaces.

==============================================================================
*/

class idRenderModelStatic : public idRenderModel {
public:
	// the inherited public interface
	static idRenderModel *Alloc();

	idRenderModelStatic();
	~idRenderModelStatic() override;

	void InitFromFile( const char *fileName ) override;
	void PartialInitFromFile( const char *fileName ) override;
	void PurgeModel() override;
	void Reset() override {};
	void LoadModel() override;
	bool IsLoaded() const override;
	void SetLevelLoadReferenced( bool referenced ) override;
	bool IsLevelLoadReferenced() override;
	void TouchData() override;
	void InitEmpty( const char *name ) override;
	void AddSurface( modelSurface_t surface ) override;
	void FinishSurfaces() override;
	void FreeVertexCache() override;
	const char *Name() const override;
	void Print() const override;
	void List() const override;
	int Memory() const override;
	ID_TIME_T Timestamp() const override;
	int NumSurfaces() const override;
	int NumBaseSurfaces() const override;
	const modelSurface_t *Surface( int surfaceNum ) const override;
	srfTriangles_t *AllocSurfaceTriangles(
		int numVerts, int numIndexes ) const override;
	void FreeSurfaceTriangles( srfTriangles_t *tris ) const override;
	srfTriangles_t *ShadowHull() const override;
	bool IsStaticWorldModel() const override;
	dynamicModel_t IsDynamicModel() const override;
	bool IsDefaultModel() const override;
	bool IsReloadable() const override;
	idRenderModel *InstantiateDynamicModel( const struct renderEntity_t *ent,
		const struct viewDef_t *view, idRenderModel *cachedModel ) override;
	int NumJoints() const override;
	const idMD5Joint *GetJoints() const override;
	jointHandle_t GetJointHandle( const char *name ) const override;
	const char *GetJointName( jointHandle_t handle ) const override;
	const idJointQuat *GetDefaultPose() const override;
	int NearestJoint( int surfaceNum, int a, int b, int c ) const override;
	idBounds Bounds( const struct renderEntity_t *ent ) const override;
	void ReadFromDemoFile( class idDemoFile *f ) override;
	void WriteToDemoFile( class idDemoFile *f ) override;
	float DepthHack() const override;

	void MakeDefaultModel();

	bool LoadASE( const char *fileName );
	bool LoadLWO( const char *fileName );
	bool LoadMA( const char *filename );

	bool ConvertASEToModelSurfaces( const struct aseModel_t &ase );
	bool ConvertLWOToModelSurfaces( const struct lwoModel_t &lwo );
	bool ConvertMAToModelSurfaces( const struct maModel_t &ma );

	bool DeleteSurfaceWithId( int id );
	void DeleteSurfacesWithNegativeId();
	bool FindSurfaceWithId( int id, int &surfaceNum );

	idList<modelSurface_t> surfaces;
	idBounds               bounds;
	int                    overlaysAdded;

protected:
	int lastModifiedFrame;
	int lastArchivedFrame;

	idStr           name;
	srfTriangles_t *shadowHull;
	bool            isStaticWorldModel;
	bool            defaulted;
	bool            purged;        // eventually we will have dynamic reloading
	bool            fastLoad;      // don't generate tangents and shadow data
	bool            reloadable;    // if not, reloadModels won't check timestamp
	bool      levelLoadReferenced; // for determining if it needs to be freed
	ID_TIME_T timeStamp;

	// the surface that takes the triangles of a material, new when it has to be
	int SurfaceForMaterial( const idMaterial *material, bool merge );
	void AddToSurface( int surfaceNum, srfTriangles_t *tri );

	// combine model surfaces with the same material
	static idCVar r_mergeModelSurfaces;
	static idCVar r_slopVertex;   // merge xyz coordinates this far apart
	static idCVar r_slopTexCoord; // merge texture coordinates this far apart
	static idCVar r_slopNormal;   // merge normals that dot less than this
};

/*
==============================================================================

    MD5 animated model

    A mesh of an MD5 model: each vertex is a sum of weighted points in the space
    of joints. UpdateSurface makes the triangles for a pose.

==============================================================================
*/

class idMD5Mesh {
	friend class idRenderModelMD5;

public:
	idMD5Mesh();
	~idMD5Mesh();

	void ParseMesh( idLexer &parser, int numJoints, const idJointMat *joints );
	void UpdateSurface( const struct renderEntity_t *ent,
		const idJointMat *joints, modelSurface_t *surf );
	idBounds CalcBounds( const idJointMat *joints );
	int NearestJoint( int a, int b, int c ) const;
	int NumVerts() const;
	int NumTris() const;
	int NumWeights() const;

private:
	idList<idVec2> texCoords;     // texture coordinates
	int            numWeights;    // number of weights
	idVec4        *scaledWeights; // joint weights

	// pairs of: joint offset + bool true if next weight is for next vertex
	int              *weightIndex;
	const idMaterial *shader;  // material applied to mesh
	int               numTris; // number of triangles

	// used to create srfTriangles_t from base frames and new vertexes
	struct deformInfo_t *deformInfo;
	int surfaceNum; // number of the static surface created for this mesh

	void TransformVerts( idDrawVert *verts, const idJointMat *joints );
	void TransformScaledVerts(
		idDrawVert *verts, const idJointMat *joints, float scale );
};

// A model with joints. It is shared by all entities that use it: the pose comes
// from the joints of the renderEntity_t.
class idRenderModelMD5 : public idRenderModelStatic {
public:
	void InitFromFile( const char *fileName ) override;
	dynamicModel_t IsDynamicModel() const override;
	idBounds Bounds( const struct renderEntity_t *ent ) const override;
	void Print() const override;
	void List() const override;
	void TouchData() override;
	void PurgeModel() override;
	void LoadModel() override;
	int Memory() const override;
	idRenderModel *InstantiateDynamicModel( const struct renderEntity_t *ent,
		const struct viewDef_t *view, idRenderModel *cachedModel ) override;
	int NumJoints() const override;
	const idMD5Joint *GetJoints() const override;
	jointHandle_t GetJointHandle( const char *name ) const override;
	const char *GetJointName( jointHandle_t handle ) const override;
	const idJointQuat *GetDefaultPose() const override;
	int NearestJoint( int surfaceNum, int a, int b, int c ) const override;

private:
	idList<idMD5Joint>  joints;
	idList<idJointQuat> defaultPose;
	idList<idMD5Mesh>   meshes;

	void CalculateBounds( const idJointMat *joints );
	void GetFrameBounds( const renderEntity_t *ent, idBounds &bounds ) const;
	void DrawJoints(
		const renderEntity_t *ent, const struct viewDef_t *view ) const;
	void ParseJoint(
		idLexer &parser, idMD5Joint *joint, idJointQuat *defaultPose );
};

/*
==============================================================================

    MD3 animated model

==============================================================================
*/

struct md3Header_t;
struct md3Surface_t;

// Vertices for each frame, the format of Quake 3. The frame comes from the
// shader parms of the entity.
class idRenderModelMD3 : public idRenderModelStatic {
public:
	~idRenderModelMD3() override;

	void InitFromFile( const char *fileName ) override;
	dynamicModel_t IsDynamicModel() const override;
	idRenderModel *InstantiateDynamicModel( const struct renderEntity_t *ent,
		const struct viewDef_t *view, idRenderModel *cachedModel ) override;
	idBounds Bounds( const struct renderEntity_t *ent ) const override;

private:
	md3Header_t *md3 = nullptr; // null when the file is damaged

	// DG: md3Shader_t::shaderIndex indexes into this array
	idList<const idMaterial *> shaders;

	const char *Validate( int size ) const;
	int FrameNum( float parm ) const;
	void LerpMeshVertexes( srfTriangles_t *tri, const struct md3Surface_t *surf,
		const float backlerp, const int frame, const int oldframe ) const;
};

/*
==============================================================================

    Liquid model

    A grid of water with waves, from a .liquid file. The waves are in the model,
    so all entities with it show the same, and only a view that draws it moves
    them on.

==============================================================================
*/

class idRenderModelLiquid : public idRenderModelStatic {
public:
	idRenderModelLiquid();

	void InitFromFile( const char *fileName ) override;
	dynamicModel_t IsDynamicModel() const override;
	idRenderModel *InstantiateDynamicModel( const struct renderEntity_t *ent,
		const struct viewDef_t *view, idRenderModel *cachedModel ) override;
	idBounds Bounds( const struct renderEntity_t *ent ) const override;

	void Reset() override;
	void IntersectBounds( const idBounds &bounds, float displacement );

private:
	modelSurface_t GenerateSurface( float lerp );
	void WaterDrop( int x, int y, float *page );
	void Update();

	int   verts_x;
	int   verts_y;
	float scale_x;
	float scale_y;
	int   time;
	int   liquid_type;
	int   update_tics;
	int   seed;

	idRandom random;

	const idMaterial *shader;

	// used to create srfTriangles_t from base frames
	// and new vertexes
	struct deformInfo_t *deformInfo;

	float density;
	float drop_height;
	int   drop_radius;
	float drop_delay;

	idList<float> pages;
	float        *page1;
	float        *page2;

	idList<idDrawVert> verts;

	int nextDropTime;
};

/*
==============================================================================

    PRT model

    Draws an idDeclParticle. The time of the view and the shader parms of the
    entity say what is seen, nothing is kept from frame to frame.

==============================================================================
*/

class idRenderModelPrt : public idRenderModelStatic {
public:
	idRenderModelPrt();

	void InitFromFile( const char *fileName ) override;
	void TouchData() override;
	dynamicModel_t IsDynamicModel() const override;
	idRenderModel *InstantiateDynamicModel( const struct renderEntity_t *ent,
		const struct viewDef_t *view, idRenderModel *cachedModel ) override;
	idBounds Bounds( const struct renderEntity_t *ent ) const override;
	float DepthHack() const override;
	int Memory() const override;

private:
	const idDeclParticle *particleSystem;
};

/*
==============================================================================

    Beam model

    The model "_BEAM": a quad from the origin of the entity to the point in its
    shader parms, turned to the view.

==============================================================================
*/

class idRenderModelBeam : public idRenderModelStatic {
public:
	dynamicModel_t IsDynamicModel() const override;
	bool IsLoaded() const override;
	idRenderModel *InstantiateDynamicModel( const struct renderEntity_t *ent,
		const struct viewDef_t *view, idRenderModel *cachedModel ) override;
	idBounds Bounds( const struct renderEntity_t *ent ) const override;
};

/*
==============================================================================

    Beam model

==============================================================================
*/
#define MAX_TRAIL_PTS 20

// A line of points that a trail is drawn along.
struct Trail_t {
	int lastUpdateTime;
	int duration;

	idVec3 pts[MAX_TRAIL_PTS];
	int    numPoints;
};

// Not implemented, id left only the declaration.
class idRenderModelTrail : public idRenderModelStatic {
	idList<Trail_t> trails;
	int             numActive;
	idBounds        trailBounds;

public:
	idRenderModelTrail();

	dynamicModel_t IsDynamicModel() const override;
	bool IsLoaded() const override;
	idRenderModel *InstantiateDynamicModel( const struct renderEntity_t *ent,
		const struct viewDef_t *view, idRenderModel *cachedModel ) override;
	idBounds Bounds( const struct renderEntity_t *ent ) const override;

	int NewTrail( idVec3 pt, int duration );
	void UpdateTrail( int index, idVec3 pt );
	void DrawTrail( int index, const struct renderEntity_t *ent,
		srfTriangles_t *tri, float globalAlpha );
};

/*
==============================================================================

    Lightning model

    Not implemented, id left only the declaration.

==============================================================================
*/

class idRenderModelLightning : public idRenderModelStatic {
public:
	dynamicModel_t IsDynamicModel() const override;
	bool IsLoaded() const override;
	idRenderModel *InstantiateDynamicModel( const struct renderEntity_t *ent,
		const struct viewDef_t *view, idRenderModel *cachedModel ) override;
	idBounds Bounds( const struct renderEntity_t *ent ) const override;
};

/*
==============================================================================

    Sprite model

    The model "_SPRITE": a quad turned to the view, its size is in the shader
    parms of the entity.

==============================================================================
*/
class idRenderModelSprite : public idRenderModelStatic {
public:
	dynamicModel_t IsDynamicModel() const override;
	bool IsLoaded() const override;
	idRenderModel *InstantiateDynamicModel( const struct renderEntity_t *ent,
		const struct viewDef_t *view, idRenderModel *cachedModel ) override;
	idBounds Bounds( const struct renderEntity_t *ent ) const override;
};
