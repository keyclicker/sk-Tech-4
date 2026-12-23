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

In addition, the Doom 3 Source Code is also subject to certain additional terms. You should have received a copy of these additional terms immediately following the terms and conditions of the GNU General Public License which accompanied the Doom 3 Source Code.  If not, please request a copy in writing from id Software at the address below.

If you have questions concerning this license or the applicable additional terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite 120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#include "../../idlib/precompiled.h"
#pragma hdrstop

#include "../tr_local.h"

/*
===============================================================================

	Null backend.

	Draws nothing, for builds and machines without a graphics API. The front
	end does all of its work, and what it uploads goes nowhere.

===============================================================================
*/

class idRenderBackendNull : public idRenderBackend {
public:
	bool			Init( const glimpParms_t &parms ) override;
	void			Shutdown() override { Sys_CloseWindow(); }
	bool			SetScreenParms( const glimpParms_t &parms ) override;

	void			ExecuteCommands( const emptyCommand_t *commands ) override { }
	void			Finish() override { }

	void			PrintInfo() const override { }

	idBackendImage *	AllocImage( const imageDesc_t &desc,
						const imageLevel_t *levels ) override { return new idBackendImage; }
	void			FreeImage( idBackendImage *image ) override { delete image; }
	void			SetImageSampling( idBackendImage *image,
						textureFilter_t filter, textureRepeat_t repeat ) override { }
	void			UploadScratch( idImage *image, const byte *rgba,
						int width, int height ) override { }
	bool			ReadImage( idBackendImage *image, int level,
						byte *data ) override { return false; }

	idBackendBuffer *	AllocBuffer( const void *data, int bytes,
						bool indexBuffer ) override { return new idBackendBuffer; }
	void			UpdateBuffer( idBackendBuffer *buffer, int offset,
						const void *data, int bytes ) override { }
	void			FreeBuffer( idBackendBuffer *buffer ) override { delete buffer; }

	bool			LoadProgram( programType_t type, int program,
						const char *text ) override { return true; }

	void			ReadPixels( const pixelRect_t &rect,
						readPixelsCallback_t callback ) override;
};

/*
==================
R_GetBackendNull
==================
*/
idRenderBackend *R_GetBackendNull() {
	static idRenderBackendNull backendNull;

	return &backendNull;
}

/*
==================
idRenderBackendNull::Init
==================
*/
bool idRenderBackendNull::Init( const glimpParms_t &parms ) {
	if ( !Sys_OpenWindow( parms ) ) {
		return false;
	}

	glConfig.vendor_string = "null";
	glConfig.renderer_string = "null";
	glConfig.version_string = "null";

	glConfig.colorBits = 32;
	glConfig.depthBits = 24;
	glConfig.stencilBits = 8;

	// images are prepared as for a real card
	glConfig.maxTextureSize = 4096;
	glConfig.maxTextureAnisotropy = 1.0f;
	glConfig.textureCompressionAvailable = true;

	return true;
}

/*
==================
idRenderBackendNull::SetScreenParms
==================
*/
bool idRenderBackendNull::SetScreenParms( const glimpParms_t &parms ) {
	Sys_SetWindowParms( parms );
	return true;
}

/*
==================
idRenderBackendNull::ReadPixels

a black picture
==================
*/
void idRenderBackendNull::ReadPixels( const pixelRect_t &rect, readPixelsCallback_t callback ) {
	idList<byte> rgba;
	rgba.SetNum( rect.width * rect.height * 4 );
	memset( rgba.Ptr(), 0, rgba.Num() );

	callback( rgba.Ptr() );
}
