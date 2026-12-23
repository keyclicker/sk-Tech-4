# Rendering backends

Design for plan tasks 1.7-1.11 and 1.13: how OpenGL moves behind an
interface, and how WebGPU goes in beside it, in a browser and natively.

Paths are those after 1.1. "Today" is id's code at that point.

Marks: **[spike]** was run in Chromium and natively, see
[Spike](#11-spike). **[estimate]** was not measured. Everything else is
read from the source.

## 1. Summary

| Question | Answer |
|---|---|
| Seam | `idRenderBackend`: runs the command list, owns GPU objects |
| Scene target | Offscreen RGBA8, drawn upside down, so row 0 is GL's row 0 |
| Present | One pass: flip, brightness, gamma |
| Shadow volumes | One two-sided draw, depth-fail or depth-pass |
| Uniforms | One ring buffer, 256-byte dynamic offsets |
| Shaders | GL loads a file: translate it. GL is fixed-function: write WGSL |
| Texture upload | CPU mip chains as today, BC, or RGBA8 as the fallback |
| Web loop | Return to the browser instead of waiting. No Asyncify, no JSPI |
| Pack files | `ArrayBuffer` outside the wasm heap, adopted by MEMFS |

What [decisions.md](decisions.md) should add. None is wrong:

- **5, command list seam.** Holds, but the list is not the whole seam.
  The front end also creates images, vertex buffers and programs, and
  reads pixels back, outside the list. The interface covers those too.
- **7, SDL3.** SDL3 dropped window gamma ramps, so `GLimp_SetGamma`
  can't be kept. Both backends apply gamma in a shader.
- **9, single thread.** Holds. The cost is a frozen page during a map
  load ([7.2](#72-every-place-that-waits)).

## 2. The seam

```
 idRenderSystemLocal, RenderWorld, Material, Image, VertexCache   shared
        |  commands            |  images, buffers, programs, pixels
 -------+----------------------+--------------  idRenderBackend  -------
        |                      |
   renderer/gl/            renderer/webgpu/ --- renderer/arb/ (to WGSL)
   desktop only            web and native
```

### 2.1 Interface

`renderer/RenderBackend.h`. No API type appears in it.

```cpp
// GPU objects. Each backend derives its own.
class idBackendImage { public: virtual ~idBackendImage() = default; };
class idBackendBuffer { public: virtual ~idBackendBuffer() = default; };

// How to keep an image. A backend that lacks a format takes RGBA8 and sets
// alpha to 1 for the opaque ones: RGB8, RGB5, BC1.
enum class imageFormat_t {
	NONE, RGBA8, RGB8, RGBA4, RGB5, LA8, I8, A8, BC1, BC1A, BC2, BC3
};

struct imageLevel_t {
	const byte *	data;
	int				bytes;
};

struct imageDesc_t {
	textureType_t	type;				// TT_2D, TT_3D, TT_CUBIC
	imageFormat_t	format;
	bool			precompressed;		// the levels have it, else RGBA8
	int				width, height, depth;
	int				numLevels;			// levels are ordered side, mip
	textureFilter_t	filter;
	textureRepeat_t	repeat;
};

struct pixelRect_t { int x, y, width, height; };	// y up, as in GL

// RGBA8, bottom row first, valid during the call only
using readPixelsCallback_t = std::function<void( const byte *pixels )>;

class idRenderBackend {
public:
	virtual			~idRenderBackend() = default;

	// Window and device. Init fills glConfig.
	virtual bool	Init( const glimpParms_t &parms ) = 0;
	virtual void	Shutdown() = 0;
	virtual bool	SetScreenParms( const glimpParms_t &parms ) = 0;
	virtual void	Resize( int width, int height ) = 0;

	// RC_* commands, in order. Presents on RC_SWAP_BUFFERS.
	virtual void	ExecuteCommands( const emptyCommand_t *commands ) = 0;
	virtual void	Finish() = 0;

	// gfxInfo, what only this API has
	virtual void	PrintInfo() const = 0;

	// Images
	virtual idBackendImage *	AllocImage( const imageDesc_t &desc,
								const imageLevel_t *levels ) = 0;
	virtual void	FreeImage( idBackendImage *image ) = 0;
	virtual void	SetImageSampling( idBackendImage *image,
						textureFilter_t filter, textureRepeat_t repeat ) = 0;
	virtual void	UploadScratch( idImage *image, const byte *rgba,
						int width, int height ) = 0;
	virtual bool	ReadImage( idBackendImage *image, int level,
						byte *data ) = 0;

	// Vertexes and indexes
	virtual idBackendBuffer *	AllocBuffer( const void *data, int bytes,
								bool indexBuffer ) = 0;
	virtual void	UpdateBuffer( idBackendBuffer *buffer, int offset,
						const void *data, int bytes ) = 0;
	virtual void	FreeBuffer( idBackendBuffer *buffer ) = 0;

	// ARB program text, by slot in the shared program table
	virtual bool	LoadProgram( programType_t type, int program,
						const char *text ) = 0;

	// May call back later. The pixels are those at the time of the call.
	virtual void	ReadPixels( const pixelRect_t &rect,
						readPixelsCallback_t callback ) = 0;
};

extern idRenderBackend *	backend;
```

Rules:

- `Free*` may be called while a frame uses the object. The backend
  defers it.
- `ReadPixels` reads what was drawn last and not yet presented: the back
  buffer. During a screenshot the swap is skipped, so the frame is still
  there, without gamma.
- Nothing else is virtual. Helpers both backends need are plain
  functions.

### 2.2 What goes where

| Today, in `renderer/` | Goes to |
|---|---|
| `tr_backend.cpp`, `draw_common.cpp`, `draw_arb2.cpp`, `tr_rendertools.cpp`, `MegaTexture.cpp`, `qgl*.h`, `glext.h` | `gl/`, same names |
| `tr_render.cpp`: draw helpers, matrix and depth hacks | `gl/tr_render.cpp` |
| `tr_render.cpp`: `RB_CreateSingleDrawInteractions`, `R_SetDrawInteraction`, `RB_GetShaderTextureMatrix`; `RB_DetermineLightScale`, `RB_BakeTextureMatrixIntoTexgen` | shared `tr_backend_common.cpp` |
| `backEndState_t` | shared part: `viewDef`, `currentSpace`, `pc`, light scale. `glState_t` goes to `gl/` |
| `R_InitOpenGL`, extension checks, `R_CheckPortableExtensions` | `gl/RenderBackendGL.cpp` |
| `idImage` loading, `R_MipMap`, downsizing, hashing, DDS parsing | stays |
| `idImage` upload, sampler, `Bind`, `CopyFramebuffer`, `UploadScratch` | `gl/Image_gl.cpp` |
| `idVertexCache` lists, LRU, temp frames, deferred frees | stays |
| `R_FindARBProgram` table, `glprogs/` reading | shared `Program.cpp` |
| `frameData_t`, `R_FrameAlloc` | stays, front end memory |

`RB_CreateSingleDrawInteractions` mixes light setup with scissor, matrix
and depth hack calls. Those go to a small callback struct:
`BeginSurface`, `DrawInteraction` and `EndSurface`. Everything else in
it is maths.

Debug lines, text and polygons are kept in the shared `tr_debug.cpp`,
the backend draws them.

### 2.3 Who owns what

| Thing | Shared side | Backend side |
|---|---|---|
| Image | `idImage`: name, parameters, CPU texels. `texnum` becomes `idBackendImage *` | texture, view, sampler |
| Bind | `idImage::PrepareForDraw()`: load on demand, partial image, `frameUsed` | `GL_BindImage`, `GL_BindNull` |
| Vertex cache | `idVertexCache`: `vbo` becomes `idBackendBuffer *`. `Position()` returns an offset and binds nothing | buffers |
| Programs | name, type, text, slot. `GL_*_PROGRAM_ARB` becomes `programType_t` | compiled object |
| Screenshots | `R_ReadTiledPixels`, TGA writing | `ReadPixels` |

`r_useIndexBuffers` becomes 1 by default. At 0, `tri->indexCache` is
never filled. Surfaces without one (GUIs, deforms) keep `tri->indexes`:
GL draws from the pointer, WebGPU copies them to a frame index buffer.
The virtual memory path (`r_useVertexBuffers 0`) goes.

### 2.4 Leaks to close

GL calls outside the files that are purely back end:

| Where | What | Fix |
|---|---|---|
| `RenderWorld_portals.cpp` `ShowPortals` | immediate-mode lines | calls back with each outline. As debug lines they would pile up while the game is paused |
| `RenderSystem.cpp` `CaptureRenderToFile` | `qglReadPixels` | `ReadPixels` |
| `RenderSystem.cpp` `BeginFrame` | `GL_FRONT`, `GL_BACK` in `setBufferCommand_t` | `bool frontBuffer` |
| `RenderSystem.cpp` `EndFrame` | `GL_CheckErrors` | into `ExecuteCommands` |
| `RenderSystem_init.cpp` | init, limits, `glFinish`, `glGetError`, `R_StencilShot` | `Init`, `Finish`; nothing called the stencil shot, deleted |
| `VertexCache.cpp` | all `qgl*BufferARB` | `*Buffer` methods |
| `Image_init.cpp`, `Image_load.cpp` | upload, filters, copies | `*Image*` methods |
| `Material.cpp` | `R_FindARBProgram( GL_... )`, `glConfig.ARBFragmentProgramAvailable` | `programType_t`; always true |
| `MegaTexture.cpp` | binds, local parameters, `qglTexSubImage2D` | GL only, see [4.9](#49-not-supported-at-first) |
| `tools/compilers/dmap/optimize.cpp` | debug drawing | deleted, with the `draw` option of `dmap` |
| `tools/compilers/renderbump` | opens a GL window | GL only; not in the web build |

`scripts/check_seam.py` finds uses of either API outside its backend.
`ctest` runs it, so CI does too.

One link is left: `Material.cpp` and `RenderSystem_init.cpp` call
`idMegaTexture`. A build without GL has to compile those calls out.

### 2.5 `glConfig`

It is in the public `RenderSystem.h`. **Keep the name**: game code and
mods know it. Drop fields only GL asks about. What is left:

`renderer_string`, `vendor_string`, `version_string`, `maxTextureSize`,
`maxTextureAnisotropy`, `colorBits`, `depthBits`, `stencilBits`,
`textureCompressionAvailable`, `vidWidth`, `vidHeight`,
`displayFrequency`, `isFullscreen`, `isInitialized`.

Extension strings and flags move to a static struct in `renderer/gl/`.

### 2.6 `r_backend`, init, `vid_restart`

```
r_backend   "gl" | "webgpu" | "null"   CVAR_INIT
```

Default: `gl` natively until 1.13 matches, `webgpu` on the web, where it
is the only one built. CMake: `SKTECH4_GL`, `SKTECH4_WEBGPU`.

`CVAR_INIT`: a window made for GL can't become a WebGPU one, and
restarting the program is cheap. It is not archived: a config file can't
set a `CVAR_INIT` either. It has the value `gl` alone until W1, which
also adds the CMake options.

| Step | Shared | Backend |
|---|---|---|
| Init | mode loop, then `vertexCache.Init`, `R_InitFrameData`, reload programs and images | `Init`: window, device, `glConfig` |
| `vid_restart` | as today: free derived data, purge images and vertex cache, reload | `Shutdown`, `Init` |
| Resize | read the size in `BeginFrame` | `Resize`: scene targets, surface |

`Init` on the web runs after the device exists
([6.1](#61-init)), so it stays synchronous.

## 3. Pull requests

GL draws the same picture after each. The check is 1.6's screenshots,
with **no** tolerance for S1-S7: same API, same machine, same pixels.
They need 1.5 merged.

| # | Pull request | Size |
|---|---|---|
| S1 | Move the GL files to `renderer/gl/`, no other change | large, mechanical |
| S2 | `idRenderBackend` with `Init`, `Shutdown`, `ExecuteCommands`, `Finish`; `r_backend`; trim `glConfig` | medium |
| S3 | Vertex cache on `idBackendBuffer`, index buffers on | small |
| S4 | Images on `idBackendImage`; split `Bind`; `UploadScratch` | large |
| S5 | Shared program table, `LoadProgram` | small |
| S6 | `ReadPixels` with a callback; screenshots, thumbnails, `envshot` | small |
| S7 | Remaining leaks, shared interaction walk, CI grep | medium |
| W1 | wgpu in CMake, device, surface, present pass, clear colour | medium |
| W2 | Images, buffers, ring, pipeline cache, generic stages: menus | large |
| W3 | Depth fill, interactions through the translator | medium |
| W4 | Stencil shadows | small |
| W5 | Fog, blend lights, subviews, `_currentRender`, new stages | medium |
| W6 | `ReadPixels`, first debug tools, GL against WebGPU test | medium |
| B1 | Emscripten preset, engine boots headless | large |
| B2 | Browser loop, waits, pack picker, saves | large |

W1-W6 are developed natively, under RenderDoc and sanitizers, so 1.13
comes with 1.10 and not after it. S1-S7 and B1 can go in parallel.

## 4. WebGPU backend

### 4.1 Files

```
renderer/webgpu/
	RenderBackendWebGPU.h	class, device state, frame state
	Device.cpp				instance, adapter, device, surface, present
	Image.cpp				formats, uploads, samplers, scratch, copies
	Buffer.cpp				vertex cache buffers, uniform and index rings
	Pipeline.cpp			state to key, pipeline cache, bind groups
	Draw.cpp				commands, views, depth, stages, fog
	DrawInteraction.cpp		lights, interactions, shadows
	Tools.cpp				r_show*
	shaders/*.wgsl			embedded by CMake
```

### 4.2 Coordinates

**Draw the scene upside down.** Every vertex shader negates clip y, so
row 0 of the scene texture is the bottom row, as in GL. The present pass
flips it back. **[spike]**

| Thing | With the flip |
|---|---|
| Viewport and scissor, `viewDef->viewport` | same numbers as GL |
| `fragment.position` in `heatHaze.vfp` | same as GL |
| `_currentRender`, `_scratch`, mirrors | same texture coordinates |
| `ReadPixels`, TGA rows | bottom first, same as GL |
| Texture uploads | unchanged, first row is t = 0 in both |
| Front face | `WGPUFrontFace_CW` everywhere, equals GL's default CCW |

Without it, each of these needs its own fix, and mods' programs would
need theirs guessed.

Depth: GL clips z to [-w, w], WebGPU to [0, w]. The epilogue:

```wgsl
// Same dot products as the ARB translator, or GL_EQUAL passes fail.
fn glPosition( v : vec4f ) -> vec4f {
	let p = vec4f( dot( v, u.mvp[0] ), dot( v, u.mvp[1] ),
				   dot( v, u.mvp[2] ), dot( v, u.mvp[3] ) );
	return vec4f( p.x, -p.y, ( p.z + p.w ) * 0.5, p.w );
}
```

`@invariant @builtin(position)` in every shader: interactions, stages
and fog test depth for equality with the depth fill. `u.mvp` holds rows.
The projection matrix stays GL's.

### 4.3 Targets and frame

| Target | Format | Usage |
|---|---|---|
| `sceneColor` | `RGBA8Unorm` | attachment, copy source, sampled |
| `sceneDepth` | `Depth24PlusStencil8` | attachment, sampled by tools |
| surface | first format it reports | attachment |

Never an sRGB format: the engine blends in gamma space.
`Depth24PlusStencil8` is always available; `Depth32FloatStencil8` is an
optional feature.

One `ExecuteCommands` is one command encoder and one submit:

| Command | Action |
|---|---|
| start | finish background image loads, open the encoder |
| `RC_SET_BUFFER` | next pass clears colour in the cases `RB_SetBuffer` does, else loads |
| `RC_DRAW_VIEW`, 3D | new pass: load colour, clear depth to 1, stencil to 128 |
| `RC_DRAW_VIEW`, 2D | continue the open pass |
| `RC_COPY_RENDER` | end pass, copy, next pass loads everything |
| `RC_SWAP_BUFFERS` | present pass into the surface texture |
| end | upload ring and temp vertexes, submit, free deferred objects |

A clear by load op ignores the scissor, which is right for the first
two. The scissored stencil clear per light is not one: it is a quad, see
[4.5](#45-shadows).

Uploads happen before the submit that uses them, whatever the order of
the calls. That is a trap:

> **[spike]** Two `wgpuQueueWriteTexture` calls on one texture, with a
> draw recorded after each: both draws show the second. A frame with two
> videos would show one video twice, because `_cinematic` is one image.

So `UploadScratch` takes a fresh texture from a small per-image pool,
once an earlier version is in the open encoder. Vertexes, indexes and
uniforms never reuse an offset within a submit. Buffers and textures
freed mid-frame are destroyed after the submit.

Native present: `wgpuSurfacePresent`. Web: returning to the browser
presents. Loops that swap several times in one task (`timeDemo`) are
fine: they get the same surface texture again. **[spike]**

On `Outdated` or `Lost` from `wgpuSurfaceGetCurrentTexture`, configure
again and skip that present. `r_swapInterval` 0 takes the first the
surface has of `Immediate`, `Mailbox` and `Fifo`, anything else `Fifo`.

**Errors.** A mod's texture or program may be one that WebGPU refuses. An
error scope around each texture, shader and pipeline finds the one to
blame. It is left out from then on, a texture becomes the default image,
and the log has a warning. wgpu-native tells at once, so no frame is lost.
A browser tells later, and the frames until then may be.

Everything else is a bug of ours: fatal in debug builds, a warning in
release builds. wgpu-native aborts when it gets an invalid command buffer,
so a frame that fails to finish is not submitted there.

**A lost device** does nothing any more. The next frame notices, asks for
another device and does a `vid_restart` with it, in a browser once it has
arrived. The console command `loseDevice` tries that out. wgpu-native has
a hole here: if a submit is what finds out, it aborts the process.

### 4.4 State to pipeline

Dynamic in WebGPU: viewport with depth range, scissor, stencil
reference, blend constant. Clamp scissors to the target: WebGPU rejects
what GL ignores. All else is in the pipeline key:

| Key part | From |
|---|---|
| shader | program slot or built-in |
| blend, write mask, depth write, depth func | `GLS_*` bits |
| cull | `cullType_t` xor `viewDef->isMirror` |
| stencil mode | off, test, volume external, volume internal, reset |
| depth bias, slope | material and shadow offsets |
| texture dimensions | 2D, cube, 3D per unit |

Vertex layout follows from the shader. Look the key up in an
`idHashIndex`; build on a miss. Pipelines of a map's materials can be
built at the end of the load to avoid hitches; do it if hitches show.

| id | WebGPU |
|---|---|
| `GLS_DEPTHFUNC_EQUAL`, `_ALWAYS`, else | `Equal`, `Always`, `LessEqual` |
| `GLS_DEPTHMASK` set | depth write off |
| `GLS_REDMASK`...`GLS_ALPHAMASK` set | that channel not written |
| `CT_FRONT_SIDED` | `CullMode_Front` **[spike]** |
| `CT_BACK_SIDED` | `CullMode_Back`; both swap in mirrors |
| `CT_TWO_SIDED` | `CullMode_None` |
| `qglPolygonOffset( f, u )` | slope `f`, bias `(int)u` |
| `weaponDepthHack` | viewport depth 0 to 0.5, projection as today |
| `modelDepthHack` | projection as today |
| `GLS_ATEST_*` | nothing, no material sets them |
| depth bounds test | none. Only an optimisation, skip it |
| `GLS_POLYMODE_LINE` | none, see [4.8](#48-debug-tools) |

`CT_FRONT_SIDED` culling GL's front face is not a typo: id's triangles
are clockwise.

Bias units: `Depth24Plus` may be a float format underneath, where one
unit shrinks with depth. In [0.5, 1) it is 2^-24, as in GL's 24 bits.
With `r_znear 3` that is everything beyond about 6 units, so decals
match. View weapons sit below it: check decals on them by eye.

### 4.5 Shadows

`RB_T_Shadow` draws a volume the view may be inside in four draws, as a
way around the depth-fail patent: a preload, then depth-pass. The patent has
expired, and per fragment the sum is plain depth-fail:

| Triangles | Preload, always | Depth-pass | Sum, z fails | Sum, z passes |
|---|---|---|---|---|
| kept by `CT_FRONT_SIDED` | -1 | +1 if z passes | -1 | 0 |
| kept by `CT_BACK_SIDED` | +1 | -1 if z passes | +1 | 0 |

All operations wrap, so order does not matter. One draw, no culling:

| Stencil mode | Front, `CW` | Back |
|---|---|---|
| volume external | pass: `DecrementWrap` | pass: `IncrementWrap` |
| volume internal | depth fail: `IncrementWrap` | depth fail: `DecrementWrap` |
| test | compare `GreaterEqual`, keep | same |
| reset | `Always`, pass: `Replace` | same |

Reference is always 128. **[spike]** 400 random triangles against random
depth: id's draws and the single draw give the same stencil in every
pixel, both modes, on both implementations.

- In mirrors swap the two columns, as `GL_Cull` does.
- Everything else in `RB_T_Shadow` stays: choice of `numIndexes`,
  `numShadowIndexesNoCaps`, `NoFrontCaps`, and `external`.
- State: no colour, no depth write, `LessEqual`, bias
  `-r_shadowPolygonOffset`, slope `r_shadowPolygonFactor`.
- Per light: if it has shadows, set its scissor and draw the reset quad.
- Order per light stays: global shadows, local interactions, local
  shadows, global interactions, translucent ones without the stencil.
- Vertexes are `shadowCache_t`, a `vec4` with w 0 or 1. `shadow.vp`
  projects them, through the translator.

GL's own path has the same one-draw form, with `glStencilOpSeparate` of
OpenGL 2.0. In 276 views of the demo maps it changed no pixel.

### 4.6 Uniforms, bind groups, vertexes

```
group 0   binding 0   vertex parameters      uniform, dynamic offset
          binding 1   fragment parameters    uniform, dynamic offset
group 1   binding 2n  texture of unit n
          binding 2n+1  its sampler
```

This is `renderer/arb/`'s default layout. Built-in WGSL uses it too, so
there is one kind of pipeline layout.

- **Ring**: a CPU array. Each draw appends its blocks at 256-byte steps
  and keeps the offsets. One `wgpuQueueWriteBuffer` before the submit
  **[spike]**. Start at 4 MB, grow between submits. Skip the append if
  the block did not change.
- **Translated programs**: walk `Shader::parameters` and copy each slot
  from the engine's `env`, `local` and matrix arrays.
- **Group 1 cache**: keyed by the units' texture and sampler ids. Ids
  count up and are never reused, so a freed image can't alias.
- **Limits**: default ones suffice. 16 textures and samplers per stage
  against 8 used, 64 KB uniform bindings, 256-byte alignment.

Vertex buffer slot 0 is `idDrawVert`, 60 bytes. Locations are the ARB
attribute numbers:

| Location | Field | Format |
|---|---|---|
| 0 | `xyz` | `Float32x3` |
| 2, 11 | `normal` | `Float32x3` |
| 3 | `color` | `Unorm8x4` |
| 8 | `st` | `Float32x2` |
| 9, 10 | `tangents[0]`, `[1]` | `Float32x3` |

Slot 1 is `dynamicTexCoords`, a `Float32x3` stream for sky texgens, at
location 8 instead of `st`. Indexes are `Uint32`: `glIndex_t` is `int`.

Built-in shaders, one uniform struct each:

| Shader | Draws | Uniforms |
|---|---|---|
| `depth` | depth fill, alpha tested, subviews | mvp, colour, texture matrix, alpha reference, clip plane |
| `stage` | old-style stages, all texgens | mvp, model rows, view origin, texture matrix, colour modulate and add |
| `fog` | fog surfaces and frustum | mvp, 4 texgen planes, colour |
| `blendlight` | blend lights | mvp, light project S, T, Q, falloff S, colour |
| `present` | swap | brightness, 1 / gamma |
| `flat` | stencil reset, debug tools | mvp, colour |

How the special cases map:

| Case | In WGSL |
|---|---|
| `SVC_MODULATE`, `SVC_INVERSE_MODULATE` | `(vertex * modulate + add) * colour`, as the interaction does |
| Texture matrix | two rows, in the vertex shader |
| Alpha test per stage | function and reference as uniforms, then `discard` |
| `TG_DIFFUSE_CUBE` | sample by normal |
| `TG_SKYBOX_CUBE`, `TG_WOBBLESKY_CUBE` | sample by slot 1 |
| `TG_SCREEN`, `TG_SCREEN2` | clip position without the flip, divide per fragment |
| `TG_REFLECT_CUBE` | `environment.vfp` or `bumpyEnvironment.vfp` |
| Mirror clip plane | `discard` in the depth fill only, later passes test `Equal` |
| Subview surfaces | blend `DstColor`, `Zero` in the depth fill |
| Fog, blend lights | stencil off, depth `Equal`; the fog frustum `LessEqual`, back sided |

### 4.7 Images

Formats, after the shared code loaded and downsized:

| Source | Uploaded as |
|---|---|
| DXT1, DXT3, DXT5 with BC | `BC1RGBAUnorm`, `BC2...`, `BC3...` |
| RXGB normal maps | `BC3RGBAUnorm`; the shader reads x from alpha, as in GL |
| DXT1 without the alpha flag | BC1, if no block uses code 3 as transparent; else decoded with alpha 1 |
| No BC feature | decode every level to RGBA8 on the CPU |
| Width or height of level 0 not a multiple of 4 | same decode |
| TGA, 24 and 32-bit DDS | RGBA8, the shared code has swapped BGR |
| Luminance, intensity, alpha | RGBA8, the shared code has expanded them |
| Uncompressed bump map | RGBA8 with red moved to alpha, as today |

WebGPU rejects BC textures whose level 0 is not a multiple of 4. The
demo has 3 of those among 3642 DDS files; all its DXT1 files have the
alpha flag. Levels smaller than a block upload as one whole block
**[spike]**.

GL asks the driver to compress TGAs: `format` is BC and `precompressed`
is false. WebGPU does not compress, so textures without a DDS take 4 to
8 times the memory.

`ReadImage` serves `image_writePrecompressedTextures`, a tool that saves
what the GL driver compressed. WebGPU returns false.

- **Mips**: the CPU already builds every chain with `R_MipMap`. Keep it:
  same pixels as GL, and no GPU mip pass to write.
- **3D and cube** upload the same way, by layer.
- **Filter**: `image_filter` maps one to one. Anisotropy above 1 needs
  all three filters linear, else clamp it to 1. `image_lodbias` has no
  WebGPU equivalent; its default is 0.
- **Clamp to zero** needs no border colour. `R_SetBorderTexels` already
  writes the border into the texels, and GL then clamps to the edge.
  Do the same. Only `_borderClamp` uses a GL border, for MegaTextures.
- **Copies** (`RC_COPY_RENDER`, `_currentRender`): end the pass,
  `CopyTextureToTexture`, begin again with load ops **[spike]**. Keep
  id's sizes: power of two, never shrinking, one extra row and column
  repeated for filtering. Texture coordinates depend on them.
- `_currentRender` is RGB in GL, so its alpha reads 1. The WebGPU copy
  keeps the scene's alpha. W5 checks whether any program reads it.

### 4.8 Debug tools

No polygon mode, no immediate mode, no depth copies in WebGPU. One line
batcher (`LineList`, frame vertexes, `flat` shader) covers most.

| When | Tools | How |
|---|---|---|
| W2 | everything that only prints; `r_showImages` | shared, or a quad |
| W6 | `r_showTris`, `r_showNormals`, `r_showShadows 1`, `r_showLights`, `r_showPortals`, `r_showSkel`, `r_showViewEntitys`, scissors, debug lines, polygons and text | line batcher; triangle edges are generated on the CPU |
| W6 | `r_showShadows 2`, `r_showVertexColor`, `r_showTexturePolarity`, `r_showTangentSpace` | `flat` with vertex colours |
| W6 | `r_showDepth`, `r_showIntensity` | full-screen pass that samples the target |
| later | `r_showOverDraw`, `r_showLightCount`, `r_showShadowCount` | stencil drawn as colour; totals by reading back the stencil aspect |
| GL only | `r_showTrace` hit drawing | |

Unsupported ones print a warning once. No silent nothing.

### 4.9 Not supported at first

| What | Why |
|---|---|
| MegaTexture | The demo does not use it. The stage is skipped with a warning |
| `TG_GLASSWARP` | Needs `arbFP_glasswarp`, a file id did not ship in the demo |
| `r_multiSamples` | Mid-frame copies would need resolves. Default is 0 |
| Partial image cache | `image_useCache` is 0 by default and needs a thread |

### 4.10 Brightness and gamma

`R_SetColorMappings` computes a 256-entry table. The present shader does
the same maths per pixel:

```wgsl
let c = textureSampleLevel( scene, point, st, 0.0 ).rgb;
return vec4f( pow( c * u.brightness, vec3f( 1.0 / u.gamma ) ), 1.0 );
```

GL gets it as a final pass that copies the back buffer to a texture.
Screenshots stay without it, as before: the ramp was in the monitor.

## 5. Shaders

One rule: **if GL loads a file, WebGPU translates that file. If GL uses
fixed function, there is WGSL by hand.** The six above are by hand.
All `glprogs/*` go through `renderer/arb/`, `interaction.vfp` and
`shadow.vp` included.

Why not a hand-written interaction for speed, and the translator only
for mods:

- Mods do override `interaction.vfp`. With two paths, theirs is the
  untested one.
- It is one light and seven samples. Nothing to win by hand.
- GL runs the same text, so a difference in a test is a backend bug.
- The text is id's data and is not in this repo. A rewrite would have to
  be checked against each version of it.

Settings: `Options { .remapDepth = true, .flipClipY = true }`, the
default binding layout, translated on `LoadProgram`, WGSL kept until
`reloadARBprograms`. If the translation fails: a warning with file and
line, and the stage is skipped, as GL does now. For `interaction.vfp`
and `shadow.vp` it is a fatal error.

W3 depends on 1.12. If that is late, W1 and W2 do not wait for it.

## 6. One source for two `webgpu.h`

Pinned:

| | Version | SHA-256 or how |
|---|---|---|
| Emscripten | 7.0.0 | emsdk |
| emdawnwebgpu | `v20260423.175430` | the port of Emscripten 7.0.0, checked by it |
| wgpu-native | `v29.0.1.1`, linux x86-64 release | `95a4d90c071005a98d03eab348beaa6b07e16eb00d1dcdb9f8348f75eb97ec5a` |

These are the current wgpu-native and the port Emscripten has built in.
Dawn's own newest is `v20261222.150506`; take it only for a fix we need.

The headers, compared by script: **every enum value, struct,
initialiser macro and function they share is identical.** What differs:

| Only in | What | Handling |
|---|---|---|
| emdawnwebgpu | canvas surface source | `#ifdef __EMSCRIPTEN__` in `Device.cpp` |
| emdawnwebgpu | multi-draw, `WriteTimestamp` in passes, 16-bit norm formats | don't use |
| wgpu-native | Xlib, XCB, Wayland, Win32, Metal surface sources | from SDL3 window properties, `Device.cpp` |
| wgpu-native | `SetImmediates` | don't use |
| wgpu-native | `wgpu.h`: polling, native features | only `wgpuDevicePoll`, `Device.cpp` |

They behave differently in two places that matter:

- **`wgpuInstanceWaitAny` panics in wgpu-native** ("not implemented"),
  and on the web it needs Asyncify or JSPI. Never call it.
- **An invalid pipeline or command buffer aborts the process** at submit
  in wgpu-native. In a browser it is a callback, and the draw is lost.
  So test natively first.
- Use `WGPUCallbackMode_AllowSpontaneous` everywhere. Native then pumps
  `wgpuInstanceProcessEvents` and `wgpuDevicePoll`. The web returns to
  the browser.

Use the C API, not `webgpu_cpp.h`: Dawn does not promise to keep that
stable, and wgpu-native has none. Start each struct from its
`WGPU_*_INIT` macro. Texture `Destroy` and `Release` both, or the memory
waits for the browser's garbage collector.

### 6.1 Init

Same code for both. The rest of `main` starts from the callback, so
`idRenderBackend::Init` finds a device and never waits.

```cpp
static void RequestDevice( void ( *ready )() ) {
	WGPURequestAdapterCallbackInfo info =
		WGPU_REQUEST_ADAPTER_CALLBACK_INFO_INIT;

	info.mode = WGPUCallbackMode_AllowSpontaneous;
	info.userdata1 = reinterpret_cast<void *>( ready );
	info.callback = []( WGPURequestAdapterStatus status,
			WGPUAdapter adapter, WGPUStringView, void *ready, void * ) {
		// check status, wgpuAdapterHasFeature( TextureCompressionBC ),
		// then wgpuAdapterRequestDevice in the same way
	};

	wgpuInstanceRequestAdapter( instance, nullptr, info );
}

int main( int argc, char **argv ) {
	instance = wgpuCreateInstance( nullptr );
	RequestDevice( StartEngine );

#ifndef __EMSCRIPTEN__
	while ( !device ) {
		wgpuInstanceProcessEvents( instance );
	}
	// ... the native loop
#endif
}
```

`main` returns on the web, and the runtime stays alive. Set
`uncapturedErrorCallbackInfo` in the device descriptor: a validation
error must fail a test, not scroll by. See [4.3](#43-targets-and-frame)
for errors and lost devices.

The web surface:

```cpp
WGPUEmscriptenSurfaceSourceCanvasHTMLSelector canvas =
	WGPU_EMSCRIPTEN_SURFACE_SOURCE_CANVAS_HTML_SELECTOR_INIT;
canvas.selector = { "#canvas", WGPU_STRLEN };

WGPUSurfaceDescriptor desc = WGPU_SURFACE_DESCRIPTOR_INIT;
desc.nextInChain = &canvas.chain;
WGPUSurface surface = wgpuInstanceCreateSurface( instance, &desc );
```

### 6.2 Build flags

```sh
# compile and link, with em++ and not emcc: the port is C++
-std=c++23 -fwasm-exceptions --use-port=emdawnwebgpu

# link only
-sALLOW_MEMORY_GROWTH -sINITIAL_MEMORY=256MB -sMAXIMUM_MEMORY=2GB
-sSTACK_SIZE=4MB -sFORCE_FILESYSTEM -lidbfs.js
--closure=1                       # release
```

`cmake/webgpu.cmake` picks the archive of wgpu-native, for Linux on x86-64
and arm64. Anywhere else `SKTECH4_WEBGPU` is off by default. Link
`lib/libwgpu_native.a` with m, dl and pthread.

The engine throws C++ exceptions from `common->Error`, hence
`-fwasm-exceptions`. The spike built and ran with these flags. The
static library adds about 16 MB.

### 6.3 `ReadPixels`

1. Encode `CopyTextureToBuffer` into a `MapRead` buffer, rows padded to
   256 bytes, and submit. The contents are now fixed.
2. `wgpuBufferMapAsync`. In the callback, unpad and call back.
3. Native: poll until done, so callers see no difference. Web: it
   arrives in a later task.

Callers move what follows the read into the callback. The save thumbnail
then lands a frame after the save, so the file sync to IndexedDB runs
after it. `R_ReadTiledPixels` counts the tiles left and writes the TGA
with the last one.

## 7. Browser

### 7.1 Main loop

`emscripten_set_main_loop( Frame, 0, false )`, one call per
`requestAnimationFrame`:

```cpp
static void Frame() {
	common->Async();				// catches up by the clock, 10 tics max

	if ( session->IsFrameReady() ) {
		common->Frame();
	}
}
```

`com_preciseTic` makes `Async` run by the clock already. `IsFrameReady`
is the `minTic` test cut from `idSessionLocal::Frame`. Native waits on
it, web returns. So the engine never spins, and a 144 Hz display does
not speed it up.

### 7.2 Every place that waits

| Where | Web |
|---|---|
| `idSessionLocal::Frame`, until the next tic | `IsFrameReady` above |
| `Sys_AsyncThread`, 60 Hz | none, called from the loop |
| `GLimp_SwapBuffers` pacing | the browser's |
| `CompleteWipe`, until the wipe ends | skip the wipe before a load; draw others as part of normal frames |
| `ShowLoadingGui`, 1 s | drop the delay |
| `ExecuteMapChange`, seconds | split: `BeginMapChange` draws the loading GUI, two frames later `FinishMapChange` loads in one go. A console command calls it, so the commands after `map` wait for it |
| `PacifierUpdate`, final percent loop | no-op: the page can't repaint |
| `MessageBox( wait )` | multiplayer, CD keys and time demos only. Return at once, print the text |
| `DownloadProgressBox`, `BackgroundDownloadThread` | not built; reads are synchronous |
| `idSoundSystemLocal` shutdown, `Sys_Sleep( 100 )` | no-op |
| `GUIFrame` after a new game from the menu | `Session::Frame` returns if no tic is due |
| `HandleNoteCommands`, `TakeNotes`, `benchmark`, AVI | not supported |
| `timeDemo` | works, the page is frozen meanwhile |
| Server loop, `Sys_Sleep( 10 )` | not built |

`Sys_Sleep` and `Sys_WaitForEvent` assert in web builds, so a missed one
is found and doesn't hang.

**The map load blocks the page.** The loading picture is still shown,
its bar does not move. If that proves too long, use JSPI for that one
thing: `PacifierUpdate` awaits a frame. It works from deep inside C++
with wasm exceptions around it **[spike]**, but only if a loop in
`main` drives the frames. A callback of `emscripten_set_main_loop` can't
suspend. Asyncify is not needed for anything.

### 7.3 Pack files

The engine reads packs with `fopen`, `fseek`, `fread`, from anywhere, at
any time. On a page's main thread neither `Blob` nor OPFS can be read
synchronously. So the bytes must be in memory, but not in the wasm heap
(`web/page/engine.js`):

```js
FS.mkdirTree( "/data/demo" );
FS.writeFile( "/data/demo/demo00.pk4", bytes, { canOwn: true } );
```

`canOwn` makes MEMFS keep that very `ArrayBuffer`. `fread` copies only
what is asked for. **[spike]**, with the 484 MB demo pack:

| Step | Result |
|---|---|
| Wasm heap growth | 0 |
| Save the picked file to OPFS | 0.8 s |
| Read it back into an `ArrayBuffer`, next visit | 0.1 s |
| 20,000 random seeks with 4 KB reads | 14 ms |

First visit: the user picks `demo00.pk4`, or drops it on the page. It is
stored in OPFS, so later visits just start. Nothing is uploaded, and the
page never links to or hosts game data.

| Passed over | Why |
|---|---|
| Copy into the wasm heap | half a gigabyte of heap that never shrinks |
| `fetch` with ranges | asynchronous, and needs a host for the data |
| File System Access handles | Chromium only; asks for permission each visit |
| `--preload-file` | bakes game data into the build |
| Engine in a Worker, OPFS sync handles | reads without the memory cost, but input, audio and SDL3 then need proxying. The way out if memory is a problem |

Saves and the config live in an IDBFS mount. Its `autoPersist` stores
every file as soon as the engine closes it, so nothing else has to ask.

### 7.4 Memory, `demo_mars_city1`

Counted from the pack, except where marked:

| What | Where | Size |
|---|---|---|
| Pack | JS | 484 MB |
| Map text while parsing: `.proc`, `.cm`, `.map`, `.aas48` | heap | 28 MB, freed |
| World vertexes and indexes | heap and GPU | 5 MB each |
| World shadow volumes | heap and GPU | 5 MB each |
| Images of materials the map names, no characters or weapons | GPU | 16 MB BC, 12 MB RGBA8 |
| Every DDS in the pack | GPU | 158 MB, an upper bound for BC |
| 1920x1080 scene colour and depth, 2048x2048 `_currentRender` | GPU | about 35 MB |
| Declarations, models, animations, sounds, game | heap | 200-350 MB **[estimate]** |

Measured by B1, headless, so without any pixels on the heap: 75 MB in
the menu, 201 MB with the map loaded, played, saved and loaded.

Start at 256 MB and allow growth to 2 GB. Growing moves the heap, so no
JS code may keep a view of it. Without BC, multiply the BC rows by 4 to
8.

Measured by B2 in headless Chromium on a desktop CPU, still without a
renderer: the heap stays at 256 MB. The map loads in 4.4 to 8.7 s, by how
busy the machine is, against 3.8 s natively. A frame of play takes 3.5 ms
at the median and 5.7 ms at the 95th percentile: input, one tic of the
game, sound and the renderer's front end.

## 8. Native WebGPU

Same backend. Different: the surface source from SDL3 properties
(`SDL_PROP_WINDOW_X11_DISPLAY_POINTER`, `..._X11_WINDOW_NUMBER`,
`..._WAYLAND_DISPLAY_POINTER`, `..._WAYLAND_SURFACE_POINTER`), the
present call, and polling.

Without a window, `Init` skips the surface and swaps present nowhere.
Tests use that.

## 9. Regression tests

GL is the reference. Both backends draw the same frame, and
`ReadPixels` returns the scene before brightness and gamma.

`scripts/screenshots.py` draws the views of `tests/screenshots/views.toml`
and compares two runs, see AGENTS.md. What makes a frame repeatable:

| Setting | Why |
|---|---|
| `com_fixedStep 1` | a frame is one tic for the game, the GUIs, the shaders and the mixer. The random seed follows the clock |
| `g_stopTime 1`, `setviewpos` | fixed moment and place |
| `image_useCompression 0` | drivers compress TGAs differently. DDS files still load as they are |
| `image_anisotropy 1`, `r_multiSamples 0` | not specified exactly by either API |
| `r_mode -1`, 1280x720 | same size |

Between two APIs also set `r_useDepthBoundsTest 0`, for the same work.
Release and sanitizer builds draw the same pixels.

| Comparison | Pass |
|---|---|
| GL against GL, same machine, S1-S7 | identical |
| WebGPU native against web, same machine | identical in the spike; allow 1 per channel |
| WebGPU against GL | 99.5% of pixels within 8 of 255 per channel, mean error below 1 |

The last row is a starting point, **not measured**. Set it in W6 from
real frames: silhouettes and shadow edges will differ by a pixel,
interiors should not. On failure write both pictures and the difference
to `/tmp`. They show game data: never commit them, nor upload them in
CI.

CI has no game data. It runs a synthetic scene like the spike's on
Mesa's software Vulkan: stencil modes, blend modes, BC, copies.

## 10. Risks

| Risk | Sign | Answer |
|---|---|---|
| `Equal` depth fails between shaders | speckled surfaces | the same dot products and `@invariant`. Held in the spike; W3 checks it with the real translator output |
| Interaction draws too slow through JS | CPU time in `wgpu*` | skip unchanged state; render bundles for static ones |
| Pipeline built mid-game | hitches | build a map's pipelines at the end of the load |
| 484 MB in JS on small machines | tab killed | the Worker design in [7.3](#73-pack-files) |
| wgpu-native breaks its API in a major version | build fails | pinned; all native-only calls are in `Device.cpp` |

## 11. Spike

One C++23 file, built against both headers. Chromium 160 with
Emscripten 7.0.0, and wgpu-native offscreen, both on an AMD Radeon 890M
with Vulkan. Not committed.

| Checked | Result |
|---|---|
| The 256x256 picture, web against native | byte for byte equal |
| y flip: rows, scissor, winding, present | as in [4.2](#42-coordinates) |
| Two-sided stencil, both volume modes | equals id's draws |
| Scissored stencil reset by quad | works, no pass split |
| BC1 with alpha test and small mips, BC3 as RXGB | right colours |
| Dynamic offsets, one write per submit | works |
| Depth bias -600 at equal depth | passes `Less`, without it fails |
| Copy mid-frame, resume with load ops | works |
| `Equal` depth across two vertex shaders, perspective matrix | every covered pixel passes |
| Two texture writes in one submit | last one wins, for both draws |
| Asynchronous init and readback | no Asyncify, no JSPI |
| 484 MB pack through `fread` | heap does not grow |

Not checked: other GPUs and browsers, a native window, the CPU decode of
BC, any real Doom 3 frame, and any comparison with GL.
