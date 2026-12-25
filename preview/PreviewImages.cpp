// SPDX-License-Identifier: GPL-3.0-or-later

#include "../edit/precompiled.h"

#include "../renderer/Image.h"
#include "PreviewImages.h"

void idPreviewImages::Begin() {
	before.clear();
	for ( const idImage *image : globalImages->images ) {
		if ( image->backendImage ) {
			before.insert( image );
		}
	}
}

void idPreviewImages::End() {
	constexpr size_t MAX_BYTES = 256u << 20;

	for ( idImage *image : globalImages->images ) {
		// what the renderer makes itself is always of use
		if ( image->backendImage && !image->generatorFunction
			&& !before.contains( image ) ) {
			std::erase( ours, image );
			ours.push_back( image );
		}
	}

	size_t bytes = 0;
	for ( const idImage *image : ours ) {
		bytes += image->StorageSize();
	}
	while ( bytes > MAX_BYTES ) {
		bytes -= ours.front()->StorageSize();
		ours.front()->PurgeImage();
		ours.pop_front();
	}
}
