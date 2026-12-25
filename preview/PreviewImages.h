// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <deque>
#include <unordered_set>

class idImage;

/*
==============================================================================

    Images that only pictures of assets need

    The renderer keeps every image that it has drawn with, and to look through
    all materials of a game would load all of its images. So the oldest ones
    go when there are too many. One that somebody else draws with as well is
    loaded again by the renderer.

==============================================================================
*/

class idPreviewImages {
public:
	// Between them somebody draws an asset, with a frame of the renderer that
	// is over at the end
	void Begin();
	void End();

private:
	std::unordered_set<const idImage *> before; // that were loaded
	std::deque<idImage *>               ours;   // the oldest first
};
