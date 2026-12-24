// SPDX-License-Identifier: GPL-3.0-or-later

#include "KitText.h"

#include <algorithm>
#include <cmath>

#include "KitUtf8.h"

/*
================
KitText_Wrap
================
*/
std::vector<std::string_view> KitText_Wrap( idKitTextSource &source,
	std::string_view text, kitTextStyle_t style, float width ) {
	std::vector<std::string_view> lines;

	const auto wrapParagraph = [&]( std::string_view paragraph ) {
		const std::span<const float> carets = source.Carets( paragraph, style );

		size_t start = 0;
		size_t space = 0; // the last place to break at, start if none

		for ( size_t at = 0; at < paragraph.size(); ) {
			const size_t next = KitUtf8_Next( paragraph, at );
			const bool   isSpace = paragraph[at] == ' ';

			// spaces may hang over the edge
			if ( !isSpace && at > start
				&& carets[next] - carets[start] > width ) {
				const size_t end = space > start ? space : at;
				lines.push_back( paragraph.substr( start, end - start ) );
				start = space > start ? space + 1 : at;
				space = start;
			}
			if ( isSpace ) {
				space = at;
			}
			at = next;
		}
		lines.push_back( paragraph.substr( start ) );
	};

	size_t start = 0;
	while ( true ) {
		const size_t end = text.find( '\n', start );
		wrapParagraph( text.substr( start, end - start ) );
		if ( end == std::string_view::npos ) {
			return lines;
		}
		start = end + 1;
	}
}

/*
================
KitText_Elide
================
*/
std::string KitText_Elide( idKitTextSource &source, std::string_view text,
	kitTextStyle_t style, float width ) {
	constexpr std::string_view ELLIPSIS = "…";

	const float                  room = width - source.Width( ELLIPSIS, style );
	const std::span<const float> carets = source.Carets( text, style );
	if ( carets.back() <= width ) {
		return std::string( text );
	}

	size_t end = 0;
	for ( size_t next = KitUtf8_Next( text, 0 ); carets[next] <= room;
		next = KitUtf8_Next( text, next ) ) {
		end = next;
	}
	while ( end > 0 && text[end - 1] == ' ' ) {
		end--;
	}
	return std::string( text.substr( 0, end ) ).append( ELLIPSIS );
}

/*
================
KitText_Hit
================
*/
size_t KitText_Hit( idKitTextSource &source, std::string_view text,
	kitTextStyle_t style, float x ) {
	const std::span<const float> carets = source.Carets( text, style );

	size_t best = 0;
	for ( size_t at = 0; at < text.size(); ) {
		at = KitUtf8_Next( text, at );
		if ( std::abs( carets[at] - x ) >= std::abs( carets[best] - x ) ) {
			break;
		}
		best = at;
	}
	return best;
}
