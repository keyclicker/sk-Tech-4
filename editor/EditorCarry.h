// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "../edit/EditGesture.h"
#include "EditorPictures.h"

/*
==============================================================================

    An asset that the mouse carries

    From the grid of the browser into a view. While it is over one the level
    already has it there, as a step that is not finished: see idEditGesture.

==============================================================================
*/

class idEditorCarry {
public:
	idEditorCarry(
		idEditSession &session, editorAsset_t asset, std::string step )
		: asset( std::move( asset ) ),
		  step( std::move( step ) ),
		  gesture( session, this->step ) {}

	const editorAsset_t &Asset() const { return asset; }
	const std::string &Step() const { return step; }

	// What dropping it here would do. No calls leave the level as it was
	void Want( std::vector<editCall_t> calls );
	bool IsOverSomething() const { return !wanted.empty(); }

	// Do it, once for a picture is enough. True if the level is another one
	bool Apply();
	// What the operations have returned, if there is something to keep
	std::optional<idJson> Finish();

	// The button is still held, but it means nothing any more
	void GiveUp();
	bool IsGivenUp() const { return isGivenUp; }

	std::optional<editError_t> TakeError() {
		return std::exchange( error, {} );
	}

private:
	editorAsset_t              asset;
	std::string                step;
	idEditGesture              gesture;
	std::vector<editCall_t>    wanted;
	bool                       isWaiting = false; // for Apply
	bool                       isGivenUp = false;
	std::optional<idJson>      results;
	std::optional<editError_t> error;
};
