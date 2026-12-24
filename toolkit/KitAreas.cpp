// SPDX-License-Identifier: GPL-3.0-or-later

#include "KitAreas.h"

#include <cstdlib>
#include <format>
#include <iterator>

#include "KitMenus.h"

constexpr float LINE = 4.0f;      // units, between two areas
constexpr float SMALLEST = 60.0f; // units, of an area
constexpr float KEY_STEP = 0.02f; // of a split

/*
==============================================================================

    idKitAreas

==============================================================================
*/

idKitAreas::idKitAreas( int content ) {
	root = Add();
	parts[root].content = content;
}

int idKitAreas::Add() {
	const auto unused =
		std::ranges::find( parts, false, &part_t::used ) - parts.begin();
	if ( unused == static_cast<ptrdiff_t>( parts.size() ) ) {
		parts.emplace_back();
	}
	parts[unused] = { .used = true };
	return static_cast<int>( unused );
}

std::vector<idKitAreas::area_t> idKitAreas::All() const {
	std::vector<area_t> all;
	const auto          add = [&]( auto &self, int part ) -> void {
        if ( IsArea( part ) ) {
            all.push_back( part );
            return;
        }
        self( self, parts[part].inside[0] );
        self( self, parts[part].inside[1] );
	};
	add( add, root );
	return all;
}

int idKitAreas::NumAreas() const {
	return static_cast<int>( All().size() );
}

// the other one in the same part
int idKitAreas::Beside( int part ) const {
	const part_t &above = parts[parts[part].above];
	return above.inside[above.inside[0] == part];
}

/*
================
idKitAreas::Split

The area keeps its number, so a new part takes its place in the tree
================
*/
idKitAreas::area_t idKitAreas::Split(
	area_t area, kitAxis_t axis, float part ) {
	const int split = Add();
	const int added = Add();
	const int above = parts[area].above;

	parts[split].above = above;
	parts[split].inside[0] = area;
	parts[split].inside[1] = added;
	parts[split].axis = axis;
	parts[split].share = part;
	parts[added].above = split;
	parts[added].content = parts[area].content;
	parts[area].above = split;

	if ( above < 0 ) {
		root = split;
	} else {
		part_t &owner = parts[above];
		owner.inside[owner.inside[1] == area] = split;
	}
	return added;
}

void idKitAreas::Close( area_t area ) {
	if ( !CanClose( area ) ) {
		return;
	}
	const int split = parts[area].above;
	const int kept = Beside( area );
	const int above = parts[split].above;

	parts[kept].above = above;
	if ( above < 0 ) {
		root = kept;
	} else {
		part_t &owner = parts[above];
		owner.inside[owner.inside[1] == split] = kept;
	}
	parts[area] = {};
	parts[split] = {};
}

bool idKitAreas::CanJoin( area_t area, area_t closing ) const {
	if ( area == closing || !CanClose( closing ) ) {
		return false;
	}
	const int grows = Beside( closing );
	int       part = area;
	while ( part >= 0 && part != grows ) {
		part = parts[part].above;
	}
	return part == grows;
}

void idKitAreas::Append( std::string &text, int part ) const {
	const part_t &here = parts[part];
	if ( IsArea( part ) ) {
		text += std::to_string( here.content );
		return;
	}
	std::format_to( std::back_inserter( text ), "{}{:.4g}(",
		here.axis == kitAxis_t::X ? 'x' : 'y', here.share );
	Append( text, here.inside[0] );
	text += ',';
	Append( text, here.inside[1] );
	text += ')';
}

std::string idKitAreas::ToText() const {
	std::string text;
	Append( text, root );
	return text;
}

// Returns -1 if it is no text of ours
int idKitAreas::Parse( std::string_view &text ) {
	const auto number = [&]() {
		const std::string digits(
			text.substr( 0, text.find_first_not_of( "0123456789.-+e" ) ) );
		text.remove_prefix( digits.size() );
		return digits.empty() ? -1.0f : strtof( digits.c_str(), nullptr );
	};
	const auto skip = [&]( char expected ) {
		const bool there = text.starts_with( expected );
		text.remove_prefix( there );
		return there;
	};

	const bool isX = text.starts_with( 'x' );
	const bool isY = text.starts_with( 'y' );
	if ( !isX && !isY ) {
		const float content = number();
		const int   area = Add();
		parts[area].content = static_cast<int>( content );
		return content < 0.0f ? -1 : area;
	}
	text.remove_prefix( 1 );

	const float share = number();
	const int   split = Add();
	if ( !( share > 0.0f && share < 1.0f ) || !skip( '(' ) ) {
		return -1;
	}
	const int first = Parse( text );
	if ( first < 0 || !skip( ',' ) ) {
		return -1;
	}
	const int second = Parse( text );
	if ( second < 0 || !skip( ')' ) ) {
		return -1;
	}

	parts[split].inside[0] = first;
	parts[split].inside[1] = second;
	parts[split].axis = isX ? kitAxis_t::X : kitAxis_t::Y;
	parts[split].share = share;
	parts[first].above = parts[second].above = split;
	return split;
}

std::expected<idKitAreas, std::string> idKitAreas::FromText(
	std::string_view text ) {
	const size_t length = text.size();
	idKitAreas   areas;
	areas.parts.clear();

	areas.root = areas.Parse( text );
	if ( areas.root < 0 || !text.empty() ) {
		return std::unexpected( std::format(
			"no areas from character {} on", length - text.size() + 1 ) );
	}
	return areas;
}

/*
==============================================================================

    The widget

==============================================================================
*/

class idAreasWidget {
public:
	idAreasWidget(
		idKit &ui, idKitAreas &areas, const kitDescribeArea_t &describe )
		: ui( ui ), areas( areas ), describe( describe ) {}

	void DescribeAll() { Describe( areas.root, 1.0f ); }

private:
	idKit                   &ui;
	idKitAreas              &areas;
	const kitDescribeArea_t &describe;

	void Describe( int part, float share );
	void DescribeLine( int part, kitId_t whole );
};

void idAreasWidget::DescribeLine( int part, kitId_t whole ) {
	idKitAreas::part_t &split = areas.parts[part];
	const bool          isX = split.axis == kitAxis_t::X;

	idKitItem line = ui.Open( kitRole_t::SPLITTER, "", std::to_string( part ) );
	line->look = kitLook_t::SPLITTER;
	line->cursor = isX ? kitCursor_t::RESIZE_X : kitCursor_t::RESIZE_Y;
	line->layout.width = isX ? KitFixed( LINE ) : KitGrow();
	line->layout.height = isX ? KitGrow() : KitFixed( LINE );

	const kitSignal_t signal = ui.Behave( line );
	const kitNode_t  *room = ui.Last( whole );
	if ( !room ) {
		return;
	}
	const float length = std::max( 1.0f, isX ? room->rect.w : room->rect.h );
	const float least = std::min( 0.5f, ui.Pixels( SMALLEST ) / length );
	const auto  move = [&]( float share ) {
        share = std::clamp( share, least, 1.0f - least );
        if ( share != split.share ) {
            split.share = share;
            ui.Used();
        }
	};

	if ( signal.dragged ) {
		const kitVec_t at = ui.Mouse() - kitVec_t{ room->rect.x, room->rect.y };
		move( ( isX ? at.x : at.y ) / length );
	}
	const kitId_t id = line.Id();
	if ( ui.TakeKey( id, isX ? KIT_KEY_LEFT : KIT_KEY_UP ) ) {
		move( split.share - KEY_STEP );
	}
	if ( ui.TakeKey( id, isX ? KIT_KEY_RIGHT : KIT_KEY_DOWN ) ) {
		move( split.share + KEY_STEP );
	}
}

void idAreasWidget::Describe( int part, float share ) {
	const kitSize_t along = KitGrow( share );

	if ( areas.IsArea( part ) ) {
		const std::string number = std::to_string( part );
		idKitItem         area = ui.Open( kitRole_t::AREA, "", number );
		area->value = ui.Keep( number );
		area->look = kitLook_t::PANEL;
		area->flags |= KIT_CLIP | KIT_HIT;
		area->layout.width = area->layout.height = along;
		describe( part, area );
		return;
	}

	// A menu may split or close one while it is described. The numbers here
	// can still be used then, and all are described again
	const idKitAreas::part_t split = areas.parts[part];

	const idKitItem whole =
		ui.Open( kitRole_t::GROUP, "", std::to_string( part ) );
	whole->layout = { .axis = split.axis, .width = along, .height = along };

	Describe( split.inside[0], split.share );
	DescribeLine( part, whole.Id() );
	Describe( split.inside[1], 1.0f - split.share );
}

void KitAreas(
	idKit &ui, idKitAreas &areas, const kitDescribeArea_t &describe ) {
	const idKitItem all = ui.Row( { .width = KitGrow(), .height = KitGrow() } );

	idAreasWidget( ui, areas, describe ).DescribeAll();
}

/*
==============================================================================

    idKitAreaHeader

==============================================================================
*/

idKitAreaHeader::idKitAreaHeader(
	idKit &ui, idKitAreas &areas, idKitAreas::area_t area )
	: ui( ui ),
	  areas( areas ),
	  area( area ),
	  areaId( ui.Parent().id ),
	  row( ui.Row( { .height = KitFixed( ui.Theme().headerHeight ),
		  .padding = { .left = 4.0f, .right = 8.0f },
		  .gap = ui.Theme().gap } ) ),
	  content( ui.Row( { .width = KitGrow(), .gap = ui.Theme().gap } ) ) {
	row->look = kitLook_t::HEADER;
	content->flags |= KIT_CLIP;
}

idKitAreaHeader::~idKitAreaHeader() {
	content.Close();
	DescribeButton();
}

void idKitAreaHeader::DescribeButton() {
	idKitItem button = ui.Open( kitRole_t::MENU, "Area" );
	button->look = kitLook_t::FLAT_BUTTON;
	button->icon = kitIcon_t::SPLIT_X;
	button->textAlign = kitAlign_t::CENTER;
	button->tip = "Split or close this area. Drag into the area to split it, "
				  "or onto another one to take its place";
	button->layout.width = button->layout.height = KitFixed( 20.0f );
	button->cursor = kitCursor_t::CROSS;

	const kitSignal_t signal = ui.Behave( button );
	if ( signal.dragged ) {
		Drag( signal );
	} else if ( signal.clicked ) {
		ui.OpenPopup( button.Id() );
	}

	if ( const auto menu = ui.Popup( button, kitRole_t::MENU, {}, "Area" ) ) {
		( *menu )->flags |= KIT_ROVING;
		( *menu )->layout.padding = KitEdges( 4.0f );

		if ( KitMenuItem( ui, "Split left and right", {},
				 { .icon = kitIcon_t::SPLIT_X } ) ) {
			areas.Split( area, kitAxis_t::X );
		}
		if ( KitMenuItem( ui, "Split top and bottom", {},
				 { .icon = kitIcon_t::SPLIT_Y } ) ) {
			areas.Split( area, kitAxis_t::Y );
		}
		KitSeparator( ui );
		if ( KitMenuItem( ui, "Close this area", {},
				 { .icon = kitIcon_t::CLOSE,
					 .disabled = !areas.CanClose( area ) } ) ) {
			areas.Close( area );
		}
		button->Set( KIT_EXPANDED );
	}
}

/*
================
idKitAreaHeader::Drag

Shows what would happen, and does it when the button is let go
================
*/
void idKitAreaHeader::Drag( const kitSignal_t &signal ) {
	const idKitTree &last = ui.LastTree();
	const kitVec_t   mouse = ui.Mouse();

	for ( int i = 0; i < last.Num(); i++ ) {
		const kitNode_t &node = last[i];
		if ( node.role != kitRole_t::AREA || !node.rect.Contains( mouse ) ) {
			continue;
		}
		const kitRect_t &rect = node.rect;

		if ( node.id != areaId ) {
			const int other = atoi( std::string( node.value ).c_str() );
			if ( areas.CanJoin( area, other ) ) {
				Preview( rect );
				if ( signal.released ) {
					areas.Close( other );
				}
			}
			return;
		}

		const bool  isX = std::abs( signal.drag.x ) > std::abs( signal.drag.y );
		const float part =
			isX ? ( mouse.x - rect.x ) / rect.w : ( mouse.y - rect.y ) / rect.h;
		const float width = ui.Pixels( 2.0f );
		Preview( isX ? kitRect_t{ mouse.x, rect.y, width, rect.h }
					 : kitRect_t{ rect.x, mouse.y, rect.w, width } );
		if ( signal.released ) {
			areas.Split( area, isX ? kitAxis_t::X : kitAxis_t::Y,
				std::clamp( part, 0.1f, 0.9f ) );
		}
		return;
	}
}

void idKitAreaHeader::Preview( const kitRect_t &rect ) {
	const idKitItem item = ui.Open( kitRole_t::GROUP, "", "preview" );
	item->look = kitLook_t::PREVIEW;
	item->layer = 1;
	item->flags |= KIT_FLOAT;
	item->floating = { .side = kitFloat_t::POINT, .point = { rect.x, rect.y } };
	item->layout.width = KitFixed( rect.w / ui.Scale() );
	item->layout.height = KitFixed( rect.h / ui.Scale() );
}
