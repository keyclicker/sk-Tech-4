// SPDX-License-Identifier: GPL-3.0-or-later

#include "precompiled.h"

#include <algorithm>
#include <chrono>

#include "../preview/webgpu/PreviewDrawing.h"
#include "EditorPictures.h"

// Pixels. More than a tile has at 100 %, which smooths the edges
constexpr int SIZE = 192;

// of the window, those before are for viewports
constexpr kitImage_t FIRST_IMAGE = 10000;

kitImage_t idEditorPictures::ImageOf( size_t slot ) {
	return FIRST_IMAGE + static_cast<kitImage_t>( slot );
}

void idEditorPictures::Begin() {
	description++;
	wanted.clear();
}

const idEditorPictures::picture_t *idEditorPictures::Find(
	const editorAsset_t &asset ) const {
	const auto found = pictures.find( asset );
	return found != pictures.end() ? &found->second : nullptr;
}

const idEditorPictures::picture_t *idEditorPictures::Want(
	const editorAsset_t &asset ) {
	const picture_t *known = Find( asset );
	if ( known && known->image != KIT_NO_IMAGE ) {
		slots[known->image - FIRST_IMAGE].used = description;
		return known;
	}
	if ( !std::ranges::contains( wanted, asset ) ) {
		wanted.push_back( asset );
	}
	return known;
}

/*
================
idEditorPictures::FindSlot

The one that nobody has looked at for the longest time
================
*/
size_t idEditorPictures::FindSlot() {
	constexpr size_t MAX_SLOTS = 512; // 75 MB

	const auto oldest = std::ranges::min_element( slots, {}, &slot_t::used );
	if ( slots.size() < MAX_SLOTS || oldest->used == description ) {
		slots.push_back(
			{ std::make_unique<idKitPicture>( device, SIZE, SIZE ) } );
		return slots.size() - 1;
	}
	pictures.at( oldest->asset ).image = KIT_NO_IMAGE;
	return oldest - slots.begin();
}

/*
================
idEditorPictures::DrawOne

The engine may not be able to: then it is known as broken
================
*/
void idEditorPictures::DrawOne(
	const editorAsset_t &asset, const setImage_t &setImage ) {
	if ( !preview ) {
		preview = std::make_unique<idPreview>();
	}
	previewAsset_t shown = { .type = asset.type, .name = asset.name };
	if ( asset.type == previewType_t::MATERIAL ) {
		shown.size = sizeOf( asset.name ).value_or( shown.size );
	}

	const size_t index = FindSlot();
	slot_t      &slot = slots[index];
	picture_t   &picture = pictures[asset];
	slot.asset = asset;
	slot.used = description;
	picture.image = ImageOf( index );

	images.Begin();
	try {
		picture.facts = preview->Show( shown );
	} catch ( const idException & ) {
		picture.facts = { .isBroken = true };
	}
	if ( !picture.facts.isBroken ) {
		PreviewDrawing_Draw( *preview, *slot.picture );
	}
	images.End();

	picture.note = Preview_Note( shown, picture.facts );
	setImage( picture.image, *slot.picture );
}

void idEditorPictures::Draw( double milliseconds, const setImage_t &setImage ) {
	using clock_type = std::chrono::steady_clock;
	const auto end = clock_type::now()
		+ std::chrono::duration<double, std::milli>( milliseconds );

	size_t num = 0;
	while ( num < wanted.size() && ( num == 0 || clock_type::now() < end ) ) {
		DrawOne( wanted[num], setImage );
		num++;
	}
	wanted.erase(
		wanted.begin(), wanted.begin() + static_cast<std::ptrdiff_t>( num ) );
}
