// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

/*
==============================================================================

    What the files of the WebGPU backend share. See docs/rendering.md.

    Device.cpp				instance, adapter, device, surface, errors
    Buffer.cpp				vertex cache buffers, streams of per-frame data
    Image.cpp				textures, samplers, uploads
    Shader.cpp				the shaders of shaders/, the ARB programs
    Pipeline.cpp			pipelines and bind groups, by what they are made of
    Frame.cpp				targets, passes, draw calls, submit and present
    Draw.cpp				the commands, views, depth fill, material stages,
                            fog
    DrawInteraction.cpp		lights and stencil shadows
    Tools.cpp				r_show*

    The scene is drawn upside down into a texture, so that rows, scissors and
    texture coordinates are those of OpenGL. Presenting it turns it over.

==============================================================================
*/

#include <algorithm>
#include <array>
#include <memory>
#include <span>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <webgpu/webgpu.h>

#include "../tr_local.h"
#include "../arb/ArbTranslator.h"
#include "webgpu_host.h"
#include "webgpu_public.h"

namespace webgpu {

/*
==============================================================================

    Device

==============================================================================
*/

// The device, and what the engine asks it for.
struct gpu_t {
	WGPUDevice device;
	WGPUQueue  queue;

	bool blockCompression; // samples BC1 to BC3
	int  maxTextureSize;
};

extern gpu_t gpu;

// Find a device if there is none, or if it was lost. It outlives the window.
// Returns false if the machine has none.
bool OpenDevice();

// A lost device ignores what we ask for. RecoverDevice starts another one and
// everything on it, before one of the next frames.
bool DeviceLost();
void RecoverDevice();
void LoseDevice_f( const idCmdArgs &args );

// Fill what glConfig says about the device.
void DescribeDevice();

// Run the callbacks that are due. Waits for all the work if asked to, a
// browser never does.
void PollDevice( bool wait );

// Print what went wrong since the last call. Returns false if anything did.
bool CheckDeviceErrors();

// Textures, shaders and pipelines have ids. They are never used again, unlike
// pointers.
uint32_t NewObjectId();

// What goes wrong between the two is the fault of an object: it is broken and
// must be left out. A browser only tells after a while, and loses the frames
// that the object is in until then.
void BeginObject();
void EndObject( uint32_t id );
bool IsBroken( uint32_t id );

// Finish and release the encoder. Returns NULL if the commands are known to
// be invalid.
WGPUCommandBuffer FinishCommands( WGPUCommandEncoder encoder );

// Submit and release the commands. Without a surface to slow us down, this
// waits for the GPU to stay a few frames behind at most.
void SubmitCommands( WGPUCommandBuffer commands );

void OpenSurface( const nativeWindow_t &window );
void CloseSurface();

// The format that pipelines for the surface need.
WGPUTextureFormat SurfaceFormat();

// The texture to draw the next picture to, NULL if there is no surface or it
// isn't ready. To be released.
WGPUTexture AcquireSurfaceTexture();
void PresentSurface();

// Where frames end if the device belongs to a host, NULL if it is ours.
const webgpuTarget_t *HostTarget();

inline WGPUStringView MakeString( const char *text ) {
	return { text, WGPU_STRLEN };
}

/*
==============================================================================

    Buffers

==============================================================================
*/

class idBackendBufferWebGPU : public idBackendBuffer {
public:
	WGPUBuffer buffer = nullptr;
	int        size = 0; // as allocated

	// Buffers that are written a piece at a time collect the pieces here.
	std::vector<byte> pending;
	int               pendingStart = 0;
	int               pendingEnd = 0; // 0 if there is nothing to upload
};

// Data for one submit, that is all written at once before it.
class idStreamBuffer {
public:
	struct slice_t {
		WGPUBuffer    buffer;
		WGPUBindGroup uniforms; // if the stream is for uniforms
		uint32_t      offset;
	};

	void Init( WGPUBufferUsage usage, int pageSize, int alignment );
	void Shutdown();

	slice_t Append( const void *data, int bytes );

	void Upload(); // before the submit
	void Reset();  // after it

private:
	struct page_t {
		WGPUBuffer              buffer;
		WGPUBindGroup           uniforms;
		std::unique_ptr<byte[]> data;
		int                     size;
		int                     used;
	};

	page_t &AddPage( int size );

	std::vector<page_t> pages;
	size_t              current = 0;

	WGPUBufferUsage usage = WGPUBufferUsage_None;
	int             pageSize = 0;
	int             alignment = 0;
};

// what the bind group of the uniforms makes visible to a shader
const int MAX_UNIFORM_BLOCK = 4096;

extern idStreamBuffer uniformStream;
extern idStreamBuffer vertexStream;
extern idStreamBuffer indexStream;

void InitBuffers();
void ShutdownBuffers();

void UploadPendingBuffers();
void CollectBuffers(); // after a submit

/*
==============================================================================

    Images

==============================================================================
*/

// A texture with the view that shaders read. The id tells it from others in the
// keys of bind groups, an address could be used again.
struct texture_t {
	WGPUTexture     texture = nullptr;
	WGPUTextureView view = nullptr;
	uint32_t        id = 0;

	int width = 0;
	int height = 0;
};

class idBackendImageWebGPU : public idBackendImage {
public:
	texture_t     current;
	textureType_t type = TT_2D;

	WGPUSampler sampler = nullptr; // shared
	int         samplerId = 0;

	bool renderable = false; // the target of a copy

	// Uploads happen before the draws that are recorded at the time. So an
	// image that changes takes another texture for each change in a frame.
	int usedInFrame = -1;

	struct spare_t {
		texture_t texture;
		int       usedInFrame;
	};
	std::vector<spare_t> spares;
};

const WGPUTextureFormat SCENE_COLOR_FORMAT = WGPUTextureFormat_RGBA8Unorm;
const WGPUTextureFormat SCENE_DEPTH_FORMAT =
	WGPUTextureFormat_Depth24PlusStencil8;

texture_t CreateTexture( int width, int height, WGPUTextureFormat format,
	WGPUTextureUsage usage, int samples = 1 );

// The GPU may still use it in the open commands.
void FreeTexture( texture_t &texture );

void ShutdownImages();
void CollectTextures(); // after a submit

// The image with texels in it, loaded if it wasn't.
idBackendImageWebGPU *PrepareImage( idImage *image );

// Give the image a texture that a pass can draw to. Returns true if it is new.
bool MakeRenderable( idImage *image, int width, int height );

// Decode the 16 texels of a block to RGBA8, stride in bytes
void DecodeBlock(
	imageFormat_t format, const byte *block, byte *texels, int stride );

/*
==============================================================================

    Shaders

==============================================================================
*/

// what a texture unit samples
enum class textureKind_t : byte {
	NONE,
	COLOR_2D,
	COLOR_CUBE,
	COLOR_3D,
	DEPTH
};

const int MAX_UNITS = arb::MAX_TEXTURE_UNITS;

using textureKinds_t = std::array<textureKind_t, MAX_UNITS>;

enum class builtin_t {
	DEPTH,        // depth fill of solid surfaces
	DEPTH_TESTED, // ... and of those with an alpha test
	STAGE,
	STAGE_CUBE,
	FOG,
	BLEND_LIGHT,
	FLAT, // one color
	TOOL, // vertex colors and a texture
	FILL, // a color over the whole viewport
	COPY,
	SHOW_DEPTH,
	SHOW_INTENSITY,
	PRESENT,

	COUNT
};

// The two stages of a pipeline, and what they want to be bound.
struct shader_t {
	uint32_t id;

	WGPUShaderModule vertex;
	WGPUShaderModule fragment;
	const char      *vertexEntry;
	const char      *fragmentEntry;

	arb::SlotMask  attributes;
	textureKinds_t textures;

	// where the values come from, for ARB programs
	std::vector<arb::Parameter> vertexParms;
	std::vector<arb::Parameter> fragmentParms;
};

const shader_t &BuiltinShader( builtin_t shader );

// The shader for two slots of the program table, NULL if either program is
// missing or broken.
const shader_t *ProgramShader( int vertexProgram, int fragmentProgram );

// The shader for a vertex program that draws one color, uniform of the
// fragment stage. NULL if the program is missing or broken.
const shader_t *FlatProgramShader( int vertexProgram );

void ShutdownShaders();

/*
==============================================================================

    Pipelines and bind groups

==============================================================================
*/

enum class vertexLayout_t : byte {
	NONE,
	DRAWVERT,
	DRAWVERT_NO_COLOR,     // the color is the constant one
	DRAWVERT_NORMAL_COORD, // texture coordinates are the normals
	DRAWVERT_SKY,          // ... or in the second buffer
	SHADOW,
	SHADOW_XYZ, // for solid geometry in a shadow buffer
	TOOL
};

// a vertex of r_show* geometry
struct toolVert_t {
	idVec3 xyz;
	byte   color[4];
	idVec2 st;
};

// the depth test and write are part of the shadow modes
enum class stencilMode_t : byte {
	OFF,
	TEST,            // where the volumes cancel out
	VOLUME_EXTERNAL, // count the faces in front of the scene
	VOLUME_INTERNAL, // ... or behind it, if the view may be inside
	RESET,
	EQUAL,
	COUNT_VISIBLE, // one more for each fragment that passes
	COUNT_ALL      // ... and each that is behind the scene
};

// What a render pass draws to, a pipeline fits only one.
enum class target_t : byte {
	SCENE, // color and depth
	COLOR,
	SURFACE
};

// All that WebGPU wants to know when a pipeline is made. There is one pipeline
// for each key that was ever drawn with.
struct pipelineKey_t {
	uint32_t shader = 0;
	int      stateBits = 0; // GLS_*
	int      depthBias = 0;
	float    depthSlope = 0.0f;

	WGPUCullMode   cull = WGPUCullMode_None;
	bool           depthTest = true;
	bool           lines = false;
	stencilMode_t  stencil = stencilMode_t::OFF;
	vertexLayout_t layout = vertexLayout_t::NONE;
	target_t       target = target_t::SCENE;
	bool           mirror = false; // swaps the sides of a volume
	int            samples = 1;    // of each pixel of the target

	bool operator==( const pipelineKey_t & ) const = default;
};

// what a unit has bound
struct textureBinding_t {
	textureKind_t   kind = textureKind_t::NONE;
	uint32_t        texture = 0;
	uint32_t        sampler = 0;
	WGPUTextureView view = nullptr;
	WGPUSampler     samplerObject = nullptr;
};

using textureBindings_t = std::array<textureBinding_t, MAX_UNITS>;

// what a cleared stencil buffer has, and shadows compare to
const int STENCIL_REFERENCE = 128;

// NULL if WebGPU can't make it.
WGPURenderPipeline FindPipeline(
	const pipelineKey_t &key, const shader_t &shader );
void ForgetPipelines( uint32_t shader );

// How many buffers a layout needs, not counting the one with constants.
int NumVertexBuffers( vertexLayout_t layout );
bool NeedsConstants( const shader_t &shader, vertexLayout_t layout );

WGPUBindGroupLayout UniformLayout();
WGPUBindGroup FindTextureGroup(
	const shader_t &shader, const textureBindings_t &bindings );
void ForgetTextureGroups( const std::vector<uint32_t> &textures );

void ShutdownPipelines();
void PrintPipelines();

/*
==============================================================================

    Frame

==============================================================================
*/

// What a draw call takes besides geometry, shader and uniforms.
struct drawState_t {
	int           stateBits = 0;
	int           cull = CT_FRONT_SIDED; // cullType_t
	bool          depthTest = true;
	bool          lines = false;
	stencilMode_t stencil = stencilMode_t::OFF;
	int           stencilReference = STENCIL_REFERENCE;

	// polygon offset, not for lines
	float offsetFactor = 0.0f;
	float offsetUnits = 0.0f;
};

// Records a list of commands, from Begin to Submit.
class idFrame {
public:
	int         number = 0; // counts the submits
	drawState_t state;

	bool IsOpen() const { return encoder != nullptr; }

	void Begin();
	void Submit();
	void Shutdown();

	// Passes over the scene. A pass goes on until something else ends it.
	void ClearColor( const idVec4 &color );
	void ClearDepth();
	void EndPass();

	// Pixels, the origin is the lower left corner. The viewport may lie
	// outside of the target in part, for screenshots in tiles. Views without
	// depth give the pixels right on an edge to the polygon OpenGL does.
	void SetViewport( int x, int y, int width, int height, bool flat );
	void SetDepthRange( float zmax );
	void SetScissor( int x, int y, int width, int height );

	// Texture units, by the slots of the shader.
	void BindImage( int unit, idImage *image );
	void BindTexture( int unit, const texture_t &texture );

	// Uniforms last until they are replaced.
	void SetUniforms( programType_t type, const void *data, int bytes );

	// The one block of a hand-written shader.
	template<class T>
	void SetUniforms( const T &block ) {
		SetUniforms( programType_t::VERTEX, &block, sizeof( block ) );
	}

	// Vertexes. The constant color is for layouts without colors.
	void SetVertexes( vertexLayout_t layout, const vertCache_t *block,
		const vertCache_t *second = nullptr );
	template<class T>
	void StreamVertexes( vertexLayout_t layout, const T *vertexes, int count ) {
		const idStreamBuffer::slice_t slice =
			vertexStream.Append( vertexes, count * sizeof( T ) );

		this->layout = layout;
		sources[0] = { slice.buffer, slice.offset };
	}
	void SetConstantColor( const idVec4 &color );

	void DrawIndexed(
		const shader_t &shader, const srfTriangles_t *tri, int numIndexes );
	void DrawIndexed(
		const shader_t &shader, const std::vector<glIndex_t> &indexes );
	void Draw( const shader_t &shader, int numVertexes );

	// Copy a part of the scene to an image, with the last row and column
	// repeated once if it doesn't fill the image.
	void CopyScene( idImage *image, int x, int y, int width, int height,
		bool useOversizedBuffer );

	// Run each pixel of the scene through a shader, within the scissor. It
	// reads the colors or the depth.
	void FilterScene( const shader_t &shader );

	// Into the window, or to where the host wants it
	void Present();

	void ReadPixels( const pixelRect_t &rect, readPixelsCallback_t callback );

private:
	void ReleasePresented();

	struct rect_t {
		int x = 0, y = 0, width = 0, height = 0;

		bool operator==( const rect_t & ) const = default;
	};

	// What a frame is drawn to
	struct targets_t {
		texture_t       color;
		texture_t       samples; // of color, if there are several in a pixel
		texture_t       depth;
		WGPUTextureView depthOnly = nullptr; // without the stencil
		texture_t       filtered;            // made when it is needed
		int             numSamples = 1;
		bool            filterable = false; // allows FilterScene
	};

	static void FreeTargets( targets_t &targets );
	void ResizeTargets();
	void PresentTo( WGPUTextureView view, int width, int height );
	void PresentToHost( const webgpuTarget_t &target );
	void BeginScenePass();
	void BeginColorPass( WGPUTextureView view, bool clear );
	bool PrepareDraw( const shader_t &shader, target_t target );
	bool ClipScissor( rect_t &clipped ) const;
	bool PrepareRects();
	void DrawIndexes(
		const shader_t &shader, WGPUBuffer buffer, uint32_t offset, int count );
	bool PreparePipeline( const shader_t &shader, target_t target );
	void PrepareUniforms();
	bool PrepareTextures( const shader_t &shader );
	void PrepareVertexes();

	WGPUCommandEncoder    encoder = nullptr;
	WGPURenderPassEncoder pass = nullptr;

	targets_t              scene;
	std::vector<targets_t> spares; // of other sizes, the last used at the end

	bool        clearColor = false;
	bool        clearDepth = false;
	idVec4      clearValue;
	WGPUTexture presented = nullptr; // of the surface, until shown

	rect_t viewport;
	bool   flat = false;
	rect_t scissor;
	float  depthRange = 1.0f;

	vertexLayout_t layout = vertexLayout_t::NONE;
	struct vertexSource_t {
		WGPUBuffer buffer = nullptr;
		uint32_t   offset = 0;

		bool operator==( const vertexSource_t & ) const = default;
	};
	vertexSource_t sources[2];

	textureBindings_t bindings;
	bool              bindingsChanged = true;

	idVec4         constantColor;
	vertexSource_t constants; // where it is, if it is used

	// by programType_t
	idStreamBuffer::slice_t uniforms[2] = {};
	std::vector<byte>       uniformData[2];

	// what the pass has set, to leave out what would change nothing
	struct passState_t {
		pipelineKey_t      key;
		WGPURenderPipeline pipeline = nullptr;
		WGPUBindGroup      uniformGroup = nullptr;
		uint32_t           uniformOffsets[2] = {};
		WGPUBindGroup      textureGroup = nullptr;
		bool               needsConstants = false;
		vertexSource_t     vertexes[3];
		WGPUBuffer         indexes = nullptr;
		rect_t             viewport;
		bool               flat = false;
		float              depthRange = -1.0f;
		rect_t             scissor;
		int                stencilReference = -1;
	};
	passState_t set;
};

extern idFrame frame;

/*
==============================================================================

    Drawing

==============================================================================
*/

// The values that ARB programs read
const int MAX_PROGRAM_ENVS = 96;
const int MAX_PROGRAM_LOCALS = 16;

struct programParms_t {
	idVec4 vertexEnv[MAX_PROGRAM_ENVS];
	idVec4 fragmentEnv[MAX_PROGRAM_ENVS];
	idVec4 vertexLocal[MAX_PROGRAM_LOCALS];
};

extern programParms_t programParms;

// The matrices of the current space, as rows. The projection has the depth
// hacks of the space in it.
struct matrices_t {
	idVec4 modelView[4];
	idVec4 projection[4];
	idVec4 mvp[4];
	idVec4 texture[4]; // of unit 0
};

extern matrices_t matrices;

// Load the uniforms that a program asks for.
void SetProgramUniforms( const shader_t &shader );

// Load the matrices of a space, unless it is the current one.
void SetSpace( const viewEntity_t *space, bool depthHacks = true );

// Relative to the view, a no-op without r_useScissor.
void SetViewScissor( const idScreenRect &rect );

void DrawSurfaceElements( const shader_t &shader, const srfTriangles_t *tri );

void DrawView( const drawSurfsCommand_t *command );
void DrawInteractions();

// The three edges of each triangle, as polygon mode has no counterpart
std::vector<glIndex_t> GetEdges( const glIndex_t *indexes, int numIndexes );

void ShowImages();
void ShowDebugTools( drawSurf_t **drawSurfs, int numDrawSurfs );

} // namespace webgpu

class idRenderBackendWebGPU : public idRenderBackend {
public:
	bool Init( const glimpParms_t &parms ) override;
	void Shutdown() override;
	bool SetScreenParms( const glimpParms_t &parms ) override;

	void ExecuteCommands( const emptyCommand_t *commands ) override;
	void Finish() override;

	void PrintInfo() const override;

	idBackendImage *AllocImage(
		const imageDesc_t &desc, const imageLevel_t *levels ) override;
	void FreeImage( idBackendImage *image ) override;
	void SetImageSampling( idBackendImage *image, textureFilter_t filter,
		textureRepeat_t repeat ) override;
	void UploadScratch(
		idImage *image, const byte *rgba, int width, int height ) override;
	bool ReadImage( idBackendImage *image, int level, byte *data ) override;

	idBackendBuffer *AllocBuffer(
		const void *data, int bytes, bool indexBuffer ) override;
	void UpdateBuffer( idBackendBuffer *buffer, int offset, const void *data,
		int bytes ) override;
	void FreeBuffer( idBackendBuffer *buffer ) override;

	bool LoadProgram(
		programType_t type, int program, const char *text ) override;

	void ReadPixels(
		const pixelRect_t &rect, readPixelsCallback_t callback ) override;
};
