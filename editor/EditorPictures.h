// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <map>
#include <optional>

#include "../preview/Preview.h"
#include "../preview/PreviewImages.h"
#include "../toolkit/webgpu/KitDevice.h"

/*
==============================================================================

    Pictures of assets

    Drawn by the engine of the editor itself, when somebody looks at them and
    between two frames of the window: as many as fit into a few milliseconds.
    They stay as long as there is room.

==============================================================================
*/

struct editorAsset_t {
	previewType_t type = previewType_t::MATERIAL;
	std::string   name; // as the engine writes it

	bool operator==( const editorAsset_t & ) const = default;
	auto operator<=>( const editorAsset_t & ) const = default;
};

class idEditorPictures {
public:
	// of a material, in units
	using sizeOf_t =
		std::function<std::optional<idVec2>( const std::string &material )>;
	using setImage_t =
		std::function<void( kitImage_t image, const idKitPicture &picture )>;

	idEditorPictures( const idKitDevice &device, sizeOf_t sizeOf )
		: device( device ), sizeOf( std::move( sizeOf ) ) {}

	struct picture_t {
		kitImage_t     image = KIT_NO_IMAGE; // gone, but it was there
		previewFacts_t facts;
		std::string    note;
	};

	// A description of the window begins, and nobody wants anything yet
	void Begin();
	// Null if there is none yet. It is drawn later, in the order of the calls
	const picture_t *Want( const editorAsset_t &asset );
	// what is known of one that was drawn at some time
	const picture_t *Find( const editorAsset_t &asset ) const;

	bool HasWork() const { return !wanted.empty(); }
	// Draw for so many milliseconds, one at least. The window hears of each
	void Draw( double milliseconds, const setImage_t &setImage );

private:
	struct slot_t {
		std::unique_ptr<idKitPicture> picture;
		editorAsset_t                 asset;
		int                           used = 0; // the last description
	};

	const idKitDevice                 &device;
	sizeOf_t                           sizeOf;
	std::unique_ptr<idPreview>         preview;
	idPreviewImages                    images;
	std::map<editorAsset_t, picture_t> pictures;
	std::vector<slot_t>                slots;
	std::vector<editorAsset_t>         wanted;
	int                                description = 0;

	static kitImage_t ImageOf( size_t slot );
	size_t FindSlot();
	void DrawOne( const editorAsset_t &asset, const setImage_t &setImage );
};
