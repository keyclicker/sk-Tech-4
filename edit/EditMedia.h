// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

/*
==============================================================================

    What the header of an image or a sound says

    Nothing is decoded, so it needs neither a GPU nor a sound device. A file
    that the engine can't use is no error here: `problem` says why.

==============================================================================
*/

struct editImageHeader_t {
	std::string format; // "TGA", "JPG", "DDS DXT5"
	int         width = 0;
	int         height = 0;
	int         bits = 0; // of a pixel, 0 if it is compressed
	bool        hasAlpha = false;
	int         numLevels = 1; // with the mipmaps in the file
	std::string problem;
};

struct editSoundHeader_t {
	std::string format; // "WAV", "OGG"
	int         numChannels = 0;
	int         sampleRate = 0;
	int         bits = 0; // of a sample, 0 if it is compressed
	double      seconds = 0;
	std::string problem;
};

// The extension of the path says what kind of file it is
editImageHeader_t EditImage_ReadHeader(
	std::string_view path, std::string_view bytes );
editSoundHeader_t EditSound_ReadHeader(
	std::string_view path, std::string_view bytes );

// Where the engine looks for an image, in this order: compressed, plain, and
// the six sides of a cube. The name is without an extension
std::vector<std::string> EditImage_Paths( const std::string &name );
// The same for a sound file: an .ogg takes the place of a .wav
std::vector<std::string> EditSound_Paths( const std::string &path );
