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

In addition, the Doom 3 Source Code is also subject to certain additional terms.
You should have received a copy of these additional terms immediately following
the terms and conditions of the GNU General Public License which accompanied the
Doom 3 Source Code.  If not, please request a copy in writing from id Software
at the address below.

If you have questions concerning this license or the applicable additional
terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite
120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#pragma once

/*
==============================================================================

    idStrList

==============================================================================
*/

using idStrList = idList<idStr>;
using idStrPtrList = idList<idStr *>;
using idStrPtr = idStr *;

/*
================
idListSortCompare<idStr>

Sorts strings alphabetically, whatever their case
================
*/
template<>
ID_INLINE int idListSortCompare<idStr>( const idStr *a, const idStr *b ) {
	return a->Icmp( *b );
}

/*
================
idListSortCompare<idStrPtr>

Sorts pointers to strings the same way
================
*/
template<>
ID_INLINE int idListSortCompare<idStrPtr>(
	const idStrPtr *a, const idStrPtr *b ) {
	return ( *a )->Icmp( **b );
}

/*
================
idStrList::Size
================
*/
template<>
ID_INLINE size_t idStrList::Size() const {
	size_t s = sizeof( *this );

	for ( const idStr &string : *this ) {
		s += string.Size();
	}

	return s;
}

/*
==============================================================================

    idStrList path sorting

==============================================================================
*/

/*
================
idListSortComparePaths

Sorts paths alphabetically, folders first
================
*/
ID_INLINE int idListSortComparePaths( const idStr *a, const idStr *b ) {
	return a->IcmpPath( *b );
}

/*
================
idStrListSortPaths

Sorts the list of path strings alphabetically and makes sure folders come first.
================
*/
ID_INLINE void idStrListSortPaths( idStrList &list ) {
	list.Sort( idListSortComparePaths );
}
