// SPDX-License-Identifier: GPL-3.0-or-later

#include "KitLayout.h"

#include <vector>

namespace {

// what the way up finds out about a node along one axis
struct need_t {
	float fit = 0.0f; // to show everything
	float min = 0.0f; // to be of any use

	// of the children so far
	float fitChildren = 0.0f;
	float minChildren = 0.0f;
	float share = 0.0f;   // that shows everything in those that grow
	float weights = 0.0f; // of them
	int   numChildren = 0;
};

class idLayoutPass {
public:
	idLayoutPass( idKitTree &tree, idKitTextSource &text,
		const kitLayoutView_t &view, std::vector<need_t> &needs )
		: tree( tree ), text( text ), view( view ), needs( needs ) {}

	void Run() {
		FindNeeds( kitAxis_t::X );
		GiveSizes( kitAxis_t::X );
		FindNeeds( kitAxis_t::Y );
		GiveSizes( kitAxis_t::Y );
		Place();

		// a popup learns only here how much room there is for it
		if ( isFloatCut ) {
			FindNeeds( kitAxis_t::Y );
			GiveSizes( kitAxis_t::Y );
			Place();
		}
	}

private:
	idKitTree             &tree;
	idKitTextSource       &text;
	const kitLayoutView_t &view;
	std::vector<need_t>   &needs;
	bool                   isFloatCut = false;

	float Pixels( float units ) const { return KitPixels( units, view.scale ); }

	// the two axes of what has two of them
	static float &Extent( kitNode_t &node, kitAxis_t axis ) {
		return axis == kitAxis_t::X ? node.rect.w : node.rect.h;
	}
	static const kitSize_t &Size( const kitNode_t &node, kitAxis_t axis ) {
		return axis == kitAxis_t::X ? node.layout.width : node.layout.height;
	}
	static bool Scrolls( const kitNode_t &node, kitAxis_t axis ) {
		return axis == kitAxis_t::X ? node.layout.scrollX : node.layout.scrollY;
	}
	float PaddingBefore( const kitNode_t &node, kitAxis_t axis ) const {
		const kitEdges_t &padding = node.layout.padding;
		return Pixels( axis == kitAxis_t::X ? padding.left : padding.top );
	}
	float Padding( const kitNode_t &node, kitAxis_t axis ) const {
		const kitEdges_t &padding = node.layout.padding;
		return PaddingBefore( node, axis )
			+ Pixels( axis == kitAxis_t::X ? padding.right : padding.bottom );
	}

	// Of the children that take part, floating ones don't
	template<class function_t>
	void ForChildren( const kitNode_t &node, function_t function ) {
		for ( int i = node.firstChild; i != KIT_NO_NODE; i = tree[i].next ) {
			if ( !tree[i].Has( KIT_FLOAT ) ) {
				function( tree[i], needs[i] );
			}
		}
	}

	need_t ContentNeed( kitNode_t &node, kitAxis_t axis );
	void FindNeeds( kitAxis_t axis );
	void GiveSizes( kitAxis_t axis );
	void ShareAlong( kitNode_t &node, float room, kitAxis_t axis );
	void GiveAcross( kitNode_t &node, float room, kitAxis_t axis );
	void Place();
	void PlaceFloat( kitNode_t &node );
	void PlaceChildren( kitNode_t &node );
};

/*
================
idLayoutPass::ContentNeed

Of the text and the icon of the node itself
================
*/
need_t idLayoutPass::ContentNeed( kitNode_t &node, kitAxis_t axis ) {
	const float icon =
		node.icon != kitIcon_t::NONE ? Pixels( KIT_ICON_SIZE ) : 0.0f;

	if ( node.text.empty() ) {
		return { .fit = icon, .min = icon };
	}

	if ( axis == kitAxis_t::X ) {
		const float gap = icon > 0.0f ? Pixels( KIT_ICON_GAP ) : 0.0f;
		const float width = std::ceil( text.Width( node.text, node.style ) );
		const bool  canShrink = node.Has( KIT_ELIDE | KIT_WRAP );

		float value = 0.0f;
		if ( node.Has( KIT_SHOWS_VALUE ) && !node.value.empty() ) {
			value = std::ceil( text.Width( node.value, node.style ) )
				+ Pixels( KIT_VALUE_GAP );
		}
		return { .fit = icon + gap + width + value,
			.min = icon + value + ( canShrink ? 0.0f : gap + width ) };
	}

	const float line = text.LineHeight( node.style );
	float       height = line;
	if ( node.Has( KIT_WRAP ) ) {
		const float room = node.rect.w - Padding( node, kitAxis_t::X );
		height = line
			* static_cast<float>(
				KitText_Wrap( text, node.text, node.style, room ).size() );
	}
	height = std::max( height, icon );
	return { .fit = height, .min = height };
}

/*
================
idLayoutPass::FindNeeds

From the leaves up
================
*/
void idLayoutPass::FindNeeds( kitAxis_t axis ) {
	needs.assign( tree.Num(), {} );

	for ( int i = tree.Num() - 1; i >= 0; i-- ) {
		kitNode_t       &node = tree[i];
		need_t          &need = needs[i];
		const kitSize_t &size = Size( node, axis );

		if ( size.kind == kitSize_t::FIXED ) {
			need.fit = need.min = Pixels( size.value );
		} else {
			const need_t content = ContentNeed( node, axis );
			need.fitChildren += need.share * need.weights;
			const float padding = Padding( node, axis );
			const float gaps = node.layout.axis == axis && need.numChildren > 1
				? Pixels( node.layout.gap )
					* static_cast<float>( need.numChildren - 1 )
				: 0.0f;

			need.fit =
				padding + std::max( content.fit, need.fitChildren + gaps );
			need.min = Scrolls( node, axis )
				? padding
				: padding + std::max( content.min, need.minChildren + gaps );

			const float min = Pixels( size.min );
			const float max = std::max( min, Pixels( size.max ) );
			need.fit = std::clamp( need.fit, min, max );
			need.min = std::clamp( need.min, min, max );
		}

		if ( node.parent == KIT_NO_NODE || node.Has( KIT_FLOAT ) ) {
			continue;
		}

		need_t &owner = needs[node.parent];
		if ( tree[node.parent].layout.axis == axis ) {
			owner.minChildren += need.min;

			// their sizes will be as their weights, so all of them grow with
			// the one that needs most
			if ( size.kind == kitSize_t::GROW ) {
				owner.share = std::max( owner.share, need.fit / size.value );
				owner.weights += size.value;
			} else {
				owner.fitChildren += need.fit;
			}
		} else {
			owner.fitChildren = std::max( owner.fitChildren, need.fit );
			owner.minChildren = std::max( owner.minChildren, need.min );
		}
		owner.numChildren++;
	}
}

/*
================
idLayoutPass::GiveSizes

From the window down
================
*/
void idLayoutPass::GiveSizes( kitAxis_t axis ) {
	const float window = axis == kitAxis_t::X ? view.width : view.height;

	for ( int i = 0; i < tree.Num(); i++ ) {
		kitNode_t &node = tree[i];

		if ( node.parent == KIT_NO_NODE ) {
			Extent( node, axis ) = window;
		} else if ( node.Has( KIT_FLOAT ) ) {
			float fit = needs[i].fit;
			if ( axis == kitAxis_t::X && node.floating.asWideAsParent ) {
				fit = std::max( fit, tree[node.parent].rect.w );
			}
			Extent( node, axis ) = std::min( fit, window );
		}

		if ( node.firstChild == KIT_NO_NODE ) {
			continue;
		}

		const float room = Extent( node, axis ) - Padding( node, axis );
		if ( node.layout.axis == axis ) {
			ShareAlong( node, room, axis );
		} else {
			GiveAcross( node, room, axis );
		}
	}
}

void idLayoutPass::ShareAlong( kitNode_t &node, float room, kitAxis_t axis ) {
	float weights = 0.0f; // of those that grow
	float grown = 0.0f;   // the least they need
	float others = 0.0f;  // what the rest would like
	float canGive = 0.0f; // and can do without
	int   numChildren = 0;

	ForChildren( node, [&]( kitNode_t &child, const need_t &need ) {
		if ( Size( child, axis ).kind == kitSize_t::GROW ) {
			weights += Size( child, axis ).value;
			grown += need.min;
		} else {
			others += need.fit;
			canGive += need.fit - need.min;
		}
		numChildren++;
	} );

	if ( numChildren > 1 ) {
		room -=
			Pixels( node.layout.gap ) * static_cast<float>( numChildren - 1 );
	}

	// too little room: everybody gives the same part of what it can
	const float missing = Scrolls( node, axis ) ? 0.0f : others + grown - room;
	const float part = missing > 0.0f && canGive > 0.0f
		? std::min( 1.0f, missing / canGive )
		: 0.0f;

	// Whole pixels: what one loses by rounding the next one gets
	float rest = 0.0f;
	float left = room;
	ForChildren( node, [&]( kitNode_t &child, const need_t &need ) {
		if ( Size( child, axis ).kind != kitSize_t::GROW ) {
			const float exact =
				need.fit - ( need.fit - need.min ) * part + rest;
			Extent( child, axis ) = std::floor( exact + 0.001f );
			rest = exact - Extent( child, axis );
			left -= Extent( child, axis );
		}
	} );

	// A share that is less than a node needs is more for nobody: it gets what
	// it needs, and the others share again
	const auto minimum = [&]( const need_t &need ) {
		return Scrolls( node, axis ) ? need.fit : need.min;
	};

	ForChildren( node, [&]( kitNode_t &child, const need_t & ) {
		if ( Size( child, axis ).kind == kitSize_t::GROW ) {
			Extent( child, axis ) = -1.0f; // not known yet
		}
	} );

	for ( bool again = true; again && weights > 0.0f; ) {
		again = false;

		ForChildren( node, [&]( kitNode_t &child, const need_t &need ) {
			if ( Extent( child, axis ) >= 0.0f ) {
				return;
			}
			const float weight = Size( child, axis ).value;
			if ( left * weight / weights < minimum( need ) ) {
				Extent( child, axis ) = minimum( need );
				left -= minimum( need );
				weights -= weight;
				again = true;
			}
		} );
	}

	float seen = 0.0f; // weights so far
	float given = 0.0f;
	ForChildren( node, [&]( kitNode_t &child, const need_t & ) {
		if ( Extent( child, axis ) < 0.0f ) {
			seen += Size( child, axis ).value;
			const float end = std::round( left * seen / weights );
			Extent( child, axis ) = end - given;
			given = end;
		}
	} );
}

void idLayoutPass::GiveAcross( kitNode_t &node, float room, kitAxis_t axis ) {
	ForChildren( node, [&]( kitNode_t &child, const need_t &need ) {
		const kitSize_t &size = Size( child, axis );
		const bool       fills = size.kind == kitSize_t::GROW
			|| ( size.kind == kitSize_t::FIT
				&& node.layout.align == kitAlign_t::STRETCH );

		float extent = need.fit;
		if ( fills && !Scrolls( node, axis ) ) {
			extent = room;
		} else if ( fills ) {
			extent = std::max( room, need.fit );
		} else if ( size.kind != kitSize_t::FIXED && !Scrolls( node, axis ) ) {
			extent = std::min( room, need.fit );
		}

		if ( size.kind != kitSize_t::FIXED ) {
			extent = std::min( std::max( extent, need.min ),
				std::max( need.min, Pixels( size.max ) ) );
		}
		Extent( child, axis ) = extent;
	} );
}

/*
================
idLayoutPass::Place

Positions and what is cut off, from the window down
================
*/
void idLayoutPass::Place() {
	for ( int i = 0; i < tree.Num(); i++ ) {
		kitNode_t &node = tree[i];

		if ( node.parent == KIT_NO_NODE ) {
			node.rect.x = node.rect.y = 0.0f;
			node.clip = node.rect;
		} else if ( node.Has( KIT_FLOAT ) ) {
			PlaceFloat( node );
			node.clip = node.rect;
		} else {
			// the parent has placed it
			node.clip = tree[node.parent].clip;
			if ( node.Has( KIT_CLIP ) ) {
				node.clip = node.clip.Intersect( node.rect );
			}
		}

		if ( node.firstChild != KIT_NO_NODE ) {
			PlaceChildren( node );
		}
	}
}

void idLayoutPass::PlaceFloat( kitNode_t &node ) {
	const kitRect_t &anchor = tree[node.parent].rect;
	kitRect_t       &rect = node.rect;

	// on the other side if there is more room
	switch ( node.floating.side ) {
		case kitFloat_t::BELOW: {
			rect.x = anchor.x;
			rect.y = anchor.Bottom();

			const float below = view.height - anchor.Bottom();
			const bool  above = rect.h > below && anchor.y > below;
			const float room = above ? anchor.y : below;

			if ( rect.h > room ) {
				rect.h = room;
				node.layout.height = { kitSize_t::FIT, 0.0f, 0.0f,
					room / view.scale };
				isFloatCut = true;
			}
			if ( above ) {
				rect.y = anchor.y - rect.h;
			}
			break;
		}
		case kitFloat_t::RIGHT:
			rect.x = anchor.Right();
			rect.y = anchor.y;
			if ( rect.Right() > view.width && anchor.x >= rect.w ) {
				rect.x = anchor.x - rect.w;
			}
			break;

		case kitFloat_t::POINT:
			rect.x = node.floating.point.x;
			rect.y = node.floating.point.y;
			break;
	}

	rect.x = std::max( 0.0f, std::min( rect.x, view.width - rect.w ) );
	rect.y = std::max( 0.0f, std::min( rect.y, view.height - rect.h ) );
}

void idLayoutPass::PlaceChildren( kitNode_t &node ) {
	const kitLayout_t &layout = node.layout;
	const kitAxis_t    along = layout.axis;
	const kitAxis_t    across =
        along == kitAxis_t::X ? kitAxis_t::Y : kitAxis_t::X;
	const float gap = Pixels( layout.gap );

	float length = -gap;
	float breadth = 0.0f;
	ForChildren( node, [&]( kitNode_t &child, const need_t & ) {
		length += Extent( child, along ) + gap;
		breadth = std::max( breadth, Extent( child, across ) );
	} );

	length = std::max( length, 0.0f );

	node.content = along == kitAxis_t::X ? kitVec_t{ length, breadth }
										 : kitVec_t{ breadth, length };
	node.content.x += Padding( node, kitAxis_t::X );
	node.content.y += Padding( node, kitAxis_t::Y );

	// what was scrolled to may be gone
	node.scrolled.x = std::clamp( std::round( node.scroll.x ), 0.0f,
		std::max( 0.0f, node.content.x - node.rect.w ) );
	node.scrolled.y = std::clamp( std::round( node.scroll.y ), 0.0f,
		std::max( 0.0f, node.content.y - node.rect.h ) );

	const float roomAlong = Extent( node, along ) - Padding( node, along );
	const float roomAcross = Extent( node, across ) - Padding( node, across );

	const auto offset = []( kitAlign_t align, float room ) {
		switch ( align ) {
			case kitAlign_t::CENTER: return std::floor( room * 0.5f );
			case kitAlign_t::END: return room;
			default: return 0.0f;
		}
	};

	float at = PaddingBefore( node, along );
	if ( length < roomAlong ) {
		at += offset( layout.justify, roomAlong - length );
	}

	ForChildren( node, [&]( kitNode_t &child, const need_t & ) {
		const float side = PaddingBefore( node, across )
			+ offset( layout.align, roomAcross - Extent( child, across ) );
		const kitVec_t position =
			along == kitAxis_t::X ? kitVec_t{ at, side } : kitVec_t{ side, at };

		child.rect.x = node.rect.x + position.x - node.scrolled.x;
		child.rect.y = node.rect.y + position.y - node.scrolled.y;
		at += Extent( child, along ) + gap;
	} );
}

} // namespace

/*
================
KitLayout
================
*/
void KitLayout(
	idKitTree &tree, idKitTextSource &text, const kitLayoutView_t &view ) {
	// kept for the next time, a picture needs the same again
	static thread_local std::vector<need_t> needs;

	idLayoutPass( tree, text, view, needs ).Run();
}

kitRect_t KitInnerRect( const kitNode_t &node, float scale ) {
	const kitEdges_t &padding = node.layout.padding;
	const float       left = KitPixels( padding.left, scale );
	const float       top = KitPixels( padding.top, scale );

	return { node.rect.x + left, node.rect.y + top,
		node.rect.w - left - KitPixels( padding.right, scale ),
		node.rect.h - top - KitPixels( padding.bottom, scale ) };
}

kitThumb_t KitThumb( float height, kitBar_t bar, float scale ) {
	constexpr float SHORTEST = 24.0f; // units, to be able to catch it

	const float shortest = std::min( height, KitPixels( SHORTEST, scale ) );
	const float length = std::max( shortest, std::round( height * bar.part ) );
	return { std::round( ( height - length ) * bar.position ), length };
}
