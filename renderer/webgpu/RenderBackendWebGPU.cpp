// SPDX-License-Identifier: GPL-3.0-or-later

#include "../../idlib/precompiled.h"
#pragma hdrstop

#include "webgpu_local.h"

using namespace webgpu;

/*
================
R_GetBackendWebGPU
================
*/
idRenderBackend *R_GetBackendWebGPU() {
	static idRenderBackendWebGPU backendWebGPU;

	return &backendWebGPU;
}

/*
================
idRenderBackendWebGPU::Init
================
*/
bool idRenderBackendWebGPU::Init( const glimpParms_t &parms ) {
	common->Printf( "Initializing the WebGPU window\n" );

	if ( !Sys_OpenWindow( parms ) ) {
		return false;
	}

	if ( !OpenDevice() ) {
		Shutdown();
		return false;
	}

	cmdSystem->AddCommand( "loseDevice", LoseDevice_f, CMD_FL_RENDERER,
		"loses the graphics device, as a driver that crashes does" );

	DescribeDevice();
	OpenSurface( WebGPUWindow_GetNative() );
	InitBuffers();

	common->Printf( "...%s, %s\n", glConfig.version_string,
		glConfig.renderer_string );
	return CheckDeviceErrors();
}

/*
================
idRenderBackendWebGPU::Shutdown

The device stays, it doesn't depend on the window. A lost one makes place in
OpenDevice
================
*/
void idRenderBackendWebGPU::Shutdown() {
	if ( gpu.device ) {
		frame.Shutdown();
		ShutdownShaders();
		ShutdownPipelines();
		ShutdownBuffers();
		ShutdownImages();
		CloseSurface();
	}

	Sys_CloseWindow();
}

/*
================
idRenderBackendWebGPU::SetScreenParms
================
*/
bool idRenderBackendWebGPU::SetScreenParms( const glimpParms_t &parms ) {
	Sys_SetWindowParms( parms );
	return true;
}

/*
================
idRenderBackendWebGPU::Finish
================
*/
void idRenderBackendWebGPU::Finish() {
	PollDevice( true );
	CheckDeviceErrors();
}

/*
================
idRenderBackendWebGPU::PrintInfo
================
*/
void idRenderBackendWebGPU::PrintInfo() const {
	common->Printf( "%s\n", gpu.blockCompression ? "BC textures"
		: "BC textures are decoded on the CPU" );
	PrintPipelines();
}

/*
================
idRenderBackendWebGPU::ReadPixels
================
*/
void idRenderBackendWebGPU::ReadPixels( const pixelRect_t &rect,
	readPixelsCallback_t callback ) {
	frame.ReadPixels( rect, std::move( callback ) );
}

/*
================
SetBuffer
================
*/
static void SetBuffer( const setBufferCommand_t *command ) {
	backEnd.frameCount = command->frameCount;

	// clear screen for debugging
	// automatically enable this with several other debug tools
	// that might leave unrendered portions of the screen
	if ( r_clear.GetFloat() || idStr::Length( r_clear.GetString() ) != 1
		|| r_lockSurfaces.GetBool() || r_singleArea.GetBool()
		|| r_showOverDraw.GetBool() ) {
		idVec4 color( 0.4f, 0.0f, 0.25f, 1.0f );
		idVec3 custom;

		if ( sscanf( r_clear.GetString(), "%f %f %f",
			&custom.x, &custom.y, &custom.z ) == 3 ) {
			color.Set( custom.x, custom.y, custom.z, 1.0f );
		} else if ( r_clear.GetInteger() == 2 ) {
			color.Set( 0.0f, 0.0f, 0.0f, 1.0f );
		} else if ( r_showOverDraw.GetBool() ) {
			color.Set( 1.0f, 1.0f, 1.0f, 1.0f );
		}
		frame.ClearColor( color );
	}
}

/*
================
CopyRender

Copy part of the current framebuffer to an image
================
*/
static void CopyRender( const copyRenderCommand_t *command ) {
	if ( r_skipCopyTexture.GetBool() || !command->image ) {
		return;
	}

	RB_LogComment( "***************** CopyRender *****************\n" );

	frame.CopyScene( command->image, command->x, command->y,
		command->imageWidth, command->imageHeight, false );
}

/*
================
SwapBuffers
================
*/
static void SwapBuffers() {
	// texture swapping test
	if ( r_showImages.GetInteger() != 0 ) {
		ShowImages();
	}

	RB_LogComment( "***************** SwapBuffers *****************\n\n\n" );

	// screenshots read the scene, and the gamma is the monitor's
	if ( !tr.takingScreenshot && !r_frontBuffer.GetBool() ) {
		frame.Present();
	}
}

/*
================
idRenderBackendWebGPU::ExecuteCommands
================
*/
void idRenderBackendWebGPU::ExecuteCommands( const emptyCommand_t *commands ) {
	if ( commands->commandId == RC_NOP && !commands->next ) {
		return;
	}

	if ( DeviceLost() ) {
		RecoverDevice();
		return;
	}

	const int startTime = Sys_Milliseconds();

	// upload any image loads that have completed
	globalImages->CompleteBackgroundImageLoads();

	frame.Begin();

	while ( commands ) {
		switch ( commands->commandId ) {
			case RC_NOP:
				break;
			case RC_DRAW_VIEW:
				DrawView(
					reinterpret_cast<const drawSurfsCommand_t *>( commands ) );
				break;
			case RC_SET_BUFFER:
				SetBuffer(
					reinterpret_cast<const setBufferCommand_t *>( commands ) );
				break;
			case RC_SWAP_BUFFERS:
				SwapBuffers();
				break;
			case RC_COPY_RENDER:
				CopyRender(
					reinterpret_cast<const copyRenderCommand_t *>( commands ) );
				break;
			default:
				common->Error( "ExecuteCommands: bad commandId" );
				break;
		}
		commands = reinterpret_cast<const emptyCommand_t *>( commands->next );
	}

	frame.Submit();

	if ( r_finish.GetBool() ) {
		PollDevice( true );
	}

	backEnd.pc.msec = Sys_Milliseconds() - startTime;
}
