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

    List template

    An array that grows by a fixed step, its granularity. Does not allocate
    memory until the first item is added. The elements are always
    initialized, plain types with zeros.

    All zeros is a valid empty list: structs with lists in them are cleared
    with memset. Pointers to elements are valid until the list grows.

==============================================================================
*/

/*
================
idListSortCompare<type>

The order of Sort if there is no other: ascending
================
*/
template<class type>
ID_INLINE int idListSortCompare( const type *a, const type *b ) {
	return *a - *b;
}

/*
================
idListNewElement<type>
================
*/
template<class type>
ID_INLINE type *idListNewElement() {
	return new type;
}

/*
================
idSwap<type>
================
*/
template<class type>
ID_INLINE void idSwap( type &a, type &b ) {
	type c = std::move( a );
	a = std::move( b );
	b = std::move( c );
}

/*
================
idMergeSort<type>

Sort elements in place. Elements that compare equal keep their order, unlike
with qsort, which leaves them as the C library likes. temp has to have room
for num elements.
================
*/
template<class type, class compare_t>
void idMergeSort( type *base, type *temp, int num, compare_t *compare ) {
	if ( num <= 1 ) {
		return;
	}

	const int half = num / 2;
	idMergeSort( base, temp, half, compare );
	idMergeSort( base + half, temp, num - half, compare );

	type       *left = base;
	type       *right = base + half;
	type *const leftEnd = right;
	type *const rightEnd = base + num;
	type       *merged = temp;

	while ( left < leftEnd && right < rightEnd ) {
		type *&smaller = compare( left, right ) <= 0 ? left : right;
		*merged++ = std::move( *smaller++ );
	}

	// what is left of the right half is in its place already
	merged = std::move( left, leftEnd, merged );
	std::move( temp, merged, base );
}

/*
================
idSort<type>

The same order on every platform, also of elements that compare equal
================
*/
template<class type, class compare_t>
void idSort( type *base, int num, compare_t *compare ) {
	if ( num > 1 ) {
		const std::unique_ptr<type[]> temp( new type[num] );
		idMergeSort( base, temp.get(), num, compare );
	}
}

template<class type>
class idList {
public:
	using cmp_t = int( const type *, const type * );
	using new_t = type();

	idList( int newgranularity = 16 );
	idList( const idList<type> &other );
	idList( idList<type> &&other ) noexcept;
	~idList();

	void Clear();             // clear the list
	int Num() const;          // returns number of elements in list
	int NumAllocated() const; // returns number of elements allocated for
	void SetGranularity( int newgranularity ); // set new granularity
	int GetGranularity() const;                // get the current granularity

	// returns total size of allocated memory
	size_t Allocated() const;

	// returns total size of allocated memory including size of list type
	size_t Size() const;

	// returns size of the used elements in the list
	size_t MemoryUsed() const;

	idList<type> &operator=( const idList<type> &other );
	idList<type> &operator=( idList<type> &&other ) noexcept;

	const type &operator[]( int index ) const;
	type &operator[]( int index );

	// resizes list to exactly the number of elements it contains
	void Condense();
	void Resize( int newsize ); // resizes list to the given number of elements

	// resizes list and sets new granularity
	void Resize( int newsize, int newgranularity );

	// set number of elements in list and resize to exactly this number if
	// necessary
	void SetNum( int newnum, bool resize = true );

	// assure list has given number of elements. Those within the memory the
	// list had before keep what was in them
	void AssureSize( int newSize );

	// assure list has given number of elements and initialize any new elements
	void AssureSize( int newSize, const type &initValue );

	// assure the pointer list has the given number of elements and allocate any
	// new elements
	void AssureSizeAlloc( int newSize, new_t *allocator );

	type *Ptr();             // returns a pointer to the list
	const type *Ptr() const; // returns a pointer to the list

	// for ( type &element : list )
	type *begin() { return list; }
	type *end() { return list + num; }
	const type *begin() const { return list; }
	const type *end() const { return list + num; }

	// returns reference to a new data element at the end of the list
	type &Alloc();
	int Append( const type &obj );           // append element
	int Append( const idList<type> &other ); // append list
	int AddUnique( const type &obj );        // add unique element

	// insert the element at the given index
	int Insert( const type &obj, int index = 0 );

	// find the index for the given element
	int FindIndex( const type &obj ) const;
	type *Find( type const &obj ) const; // find pointer to the given element

	// find the index for the first null pointer in the list
	int FindNull() const;

	// returns the index for the pointer to an element in the list
	int IndexOf( const type *obj ) const;
	bool RemoveIndex( int index );  // remove the element at the given index
	bool Remove( const type &obj ); // remove the element
	void Sort( cmp_t *compare = idListSortCompare<type> );
	void SortSubSection( int startIndex, int endIndex,
		cmp_t *compare = idListSortCompare<type> );
	void Swap( idList<type> &other ) noexcept; // swap the lists' contents
	void DeleteContents( bool clear ); // delete the contents of the list

private:
	int   num;         // number of elements in use
	int   size;        // number of elements in memory
	int   granularity; // size is usually a multiple of this
	type *list;

	void Grow( int minSize );
};

/*
================
idList<type>::idList( int )
================
*/
template<class type>
ID_INLINE idList<type>::idList( int newgranularity ) {
	assert( newgranularity > 0 );

	list = nullptr;
	granularity = newgranularity;
	Clear();
}

/*
================
idList<type>::idList( const idList<type> &other )
================
*/
template<class type>
ID_INLINE idList<type>::idList( const idList<type> &other ) {
	list = nullptr;
	*this = other;
}

/*
================
idList<type>::idList( idList<type> &&other )

Leaves an empty list behind
================
*/
template<class type>
ID_INLINE idList<type>::idList( idList<type> &&other ) noexcept
	: num( std::exchange( other.num, 0 ) ),
	  size( std::exchange( other.size, 0 ) ),
	  granularity( other.granularity ),
	  list( std::exchange( other.list, nullptr ) ) {}

/*
================
idList<type>::~idList<type>
================
*/
template<class type>
ID_INLINE idList<type>::~idList() {
	Clear();
}

/*
================
idList<type>::Clear

Frees up the memory allocated by the list.  Assumes that type automatically
handles freeing up memory.
================
*/
template<class type>
ID_INLINE void idList<type>::Clear() {
	delete[] list;

	list = nullptr;
	num = 0;
	size = 0;
}

/*
================
idList<type>::DeleteContents

Calls the destructor of all elements in the list.  Conditionally frees up memory
used by the list. Note that this only works on lists containing pointers to
objects and will cause a compiler error if called with non-pointers.  Since the
list was not responsible for allocating the object, it has no information on
whether the object still exists or not, so care must be taken to ensure that the
pointers are still valid when this function is called.  Function will set all
pointers in the list to null.
================
*/
template<class type>
ID_INLINE void idList<type>::DeleteContents( bool clear ) {
	// a destructor may look at the list
	for ( int i = 0; i < num; i++ ) {
		delete list[i];
		list[i] = nullptr;
	}

	if ( clear ) {
		Clear();
	} else {
		std::fill( list + num, list + size, nullptr );
	}
}

/*
================
idList<type>::Allocated

return total memory allocated for the list in bytes, but doesn't take into
account additional memory allocated by type
================
*/
template<class type>
ID_INLINE size_t idList<type>::Allocated() const {
	return size * sizeof( type );
}

/*
================
idList<type>::Size

return total size of list in bytes, but doesn't take into account additional
memory allocated by type
================
*/
template<class type>
ID_INLINE size_t idList<type>::Size() const {
	return sizeof( idList<type> ) + Allocated();
}

/*
================
idList<type>::MemoryUsed
================
*/
template<class type>
ID_INLINE size_t idList<type>::MemoryUsed() const {
	return num * sizeof( *list );
}

/*
================
idList<type>::Num

Returns the number of elements currently contained in the list.
Note that this is NOT an indication of the memory allocated.
================
*/
template<class type>
ID_INLINE int idList<type>::Num() const {
	return num;
}

/*
================
idList<type>::NumAllocated

Returns the number of elements currently allocated for.
================
*/
template<class type>
ID_INLINE int idList<type>::NumAllocated() const {
	return size;
}

/*
================
idList<type>::SetNum

Resize to the exact size specified irregardless of granularity
================
*/
template<class type>
ID_INLINE void idList<type>::SetNum( int newnum, bool resize ) {
	assert( newnum >= 0 );
	if ( resize || newnum > size ) {
		Resize( newnum );
	}
	num = newnum;
}

/*
================
idList<type>::SetGranularity

Sets the base size of the array and resizes the array to match.
================
*/
template<class type>
ID_INLINE void idList<type>::SetGranularity( int newgranularity ) {
	assert( newgranularity > 0 );
	granularity = newgranularity;

	if ( list ) {
		// resize it to the closest level of granularity
		int newsize = num + granularity - 1;
		newsize -= newsize % granularity;
		Resize( newsize );
	}
}

/*
================
idList<type>::GetGranularity

Get the current granularity.
================
*/
template<class type>
ID_INLINE int idList<type>::GetGranularity() const {
	return granularity;
}

/*
================
idList<type>::Condense

Resizes the array to exactly the number of elements it contains or frees up
memory if empty.
================
*/
template<class type>
ID_INLINE void idList<type>::Condense() {
	Resize( num );
}

/*
================
idList<type>::Resize

Allocates memory for the amount of elements requested while keeping the contents
intact.
================
*/
template<class type>
ID_INLINE void idList<type>::Resize( int newsize ) {
	assert( newsize >= 0 );

	// free up the list if no data is being reserved
	if ( newsize <= 0 ) {
		Clear();
		return;
	}

	if ( newsize == size ) {
		// not changing the size, so just exit
		return;
	}

	type *const old = list;
	list = new type[newsize]();
	size = newsize;
	num = Min( num, size );

	std::move( old, old + num, list );
	delete[] old;
}

/*
================
idList<type>::Resize
================
*/
template<class type>
ID_INLINE void idList<type>::Resize( int newsize, int newgranularity ) {
	assert( newgranularity > 0 );
	granularity = newgranularity;

	Resize( newsize );
}

/*
================
idList<type>::Grow

Makes room for at least minSize elements, in steps of the granularity.
================
*/
template<class type>
ID_INLINE void idList<type>::Grow( int minSize ) {
	// a list that was cleared with memset has no granularity
	if ( granularity == 0 ) {
		granularity = 16;
	}

	minSize += granularity - 1;
	Resize( minSize - minSize % granularity );
}

/*
================
idList<type>::AssureSize

Makes sure the list has at least the given number of elements.
================
*/
template<class type>
ID_INLINE void idList<type>::AssureSize( int newSize ) {
	if ( newSize > size ) {
		Grow( newSize );
	}

	num = newSize;
}

/*
================
idList<type>::AssureSize

Makes sure the list has at least the given number of elements and initialize any
elements not yet initialized.
================
*/
template<class type>
ID_INLINE void idList<type>::AssureSize( int newSize, const type &initValue ) {
	if ( newSize > size ) {
		// initValue may be an element of this list, which Grow frees
		// NOLINTNEXTLINE(performance-unnecessary-copy-initialization)
		const type value( initValue );
		const int  oldSize = size;

		num = size;
		Grow( newSize );
		std::fill( list + oldSize, list + size, value );
	}

	num = newSize;
}

/*
================
idList<type>::AssureSizeAlloc

Makes sure the list has at least the given number of elements and allocates any
elements using the allocator.

NOTE: This function can only be called on lists containing pointers. Calling it
on non-pointer lists will cause a compiler error.
================
*/
template<class type>
ID_INLINE void idList<type>::AssureSizeAlloc( int newSize, new_t *allocator ) {
	if ( newSize > size ) {
		const int oldSize = size;

		num = size;
		Grow( newSize );
		std::generate( list + oldSize, list + size, allocator );
	}

	num = newSize;
}

/*
================
idList<type>::operator=

Copies the contents and size attributes of another list.
================
*/
template<class type>
ID_INLINE idList<type> &idList<type>::operator=( const idList<type> &other ) {
	if ( this == &other ) {
		return *this;
	}

	Clear();

	granularity = other.granularity;

	if ( other.size ) {
		list = new type[other.size]();
		size = other.size;
		num = other.num;
		std::copy( other.begin(), other.end(), list );
	}

	return *this;
}

/*
================
idList<type>::operator=

Takes the contents and size attributes of another list, which is empty
afterwards.
================
*/
template<class type>
ID_INLINE idList<type> &idList<type>::operator=(
	idList<type> &&other ) noexcept {
	idList<type> moved( std::move( other ) );
	Swap( moved );

	return *this;
}

/*
================
idList<type>::operator[] const

Access operator.  Index must be within range or an assert will be issued in
debug builds. Release builds do no range checking.
================
*/
template<class type>
ID_INLINE const type &idList<type>::operator[]( int index ) const {
	assert( index >= 0 );
	assert( index < num );

	return list[index];
}

/*
================
idList<type>::operator[]

Access operator.  Index must be within range or an assert will be issued in
debug builds. Release builds do no range checking.
================
*/
template<class type>
ID_INLINE type &idList<type>::operator[]( int index ) {
	assert( index >= 0 );
	assert( index < num );

	return list[index];
}

/*
================
idList<type>::Ptr

Returns a pointer to the begining of the array.

Note: may return null if the list is empty.
================
*/
template<class type>
ID_INLINE type *idList<type>::Ptr() {
	return list;
}

/*
================
idList<type>::Ptr const

Returns a pointer to the begining of the array.

Note: may return null if the list is empty.
================
*/
template<class type>
ID_INLINE const type *idList<type>::Ptr() const {
	return list;
}

/*
================
idList<type>::Alloc

Returns a reference to a new data element at the end of the list. It has what
was left in its memory by an element removed before.
================
*/
template<class type>
ID_INLINE type &idList<type>::Alloc() {
	if ( num == size ) {
		Grow( size + 1 );
	}

	return list[num++];
}

/*
================
idList<type>::Append

Increases the size of the list by one element and copies the supplied data into
it.

Returns the index of the new element.
================
*/
template<class type>
ID_INLINE int idList<type>::Append( type const &obj ) {
	if ( num == size ) {
		// obj may be an element of this list
		type value( obj );

		Grow( size + 1 );
		list[num] = std::move( value );
	} else {
		list[num] = obj;
	}

	return num++;
}

/*
================
idList<type>::Insert

Increases the size of the list by at leat one element if necessary
and inserts the supplied data into it.

Returns the index of the new element.
================
*/
template<class type>
ID_INLINE int idList<type>::Insert( type const &obj, int index ) {
	// obj may be an element of this list
	type value( obj );

	if ( num == size ) {
		Grow( size + 1 );
	}

	index = Max( 0, Min( index, num ) );
	std::move_backward( list + index, list + num, list + num + 1 );
	list[index] = std::move( value );
	num++;

	return index;
}

/*
================
idList<type>::Append

adds the other list to this one

Returns the size of the new combined list
================
*/
template<class type>
ID_INLINE int idList<type>::Append( const idList<type> &other ) {
	// other may be this list
	const int n = other.Num();
	for ( int i = 0; i < n; i++ ) {
		Append( other[i] );
	}

	return Num();
}

/*
================
idList<type>::AddUnique

Adds the data to the list if it doesn't already exist.  Returns the index of the
data in the list.
================
*/
template<class type>
ID_INLINE int idList<type>::AddUnique( type const &obj ) {
	const int index = FindIndex( obj );

	return index >= 0 ? index : Append( obj );
}

/*
================
idList<type>::FindIndex

Searches for the specified data in the list and returns it's index.  Returns -1
if the data is not found.
================
*/
template<class type>
ID_INLINE int idList<type>::FindIndex( type const &obj ) const {
	for ( int i = 0; i < num; i++ ) {
		if ( list[i] == obj ) {
			return i;
		}
	}

	return -1;
}

/*
================
idList<type>::Find

Searches for the specified data in the list and returns it's address. Returns
null if the data is not found.
================
*/
template<class type>
ID_INLINE type *idList<type>::Find( type const &obj ) const {
	const int i = FindIndex( obj );

	return i >= 0 ? &list[i] : nullptr;
}

/*
================
idList<type>::FindNull

Searches for a null pointer in the list.  Returns -1 if null is not found.

NOTE: This function can only be called on lists containing pointers. Calling it
on non-pointer lists will cause a compiler error.
================
*/
template<class type>
ID_INLINE int idList<type>::FindNull() const {
	return FindIndex( nullptr );
}

/*
================
idList<type>::IndexOf

Takes a pointer to an element in the list and returns the index of the element.
This is NOT a guarantee that the object is really in the list.
Function will assert in debug builds if pointer is outside the bounds of the
list, but remains silent in release builds.
================
*/
template<class type>
ID_INLINE int idList<type>::IndexOf( type const *objptr ) const {
	const int index = static_cast<int>( objptr - list );

	assert( index >= 0 );
	assert( index < num );

	return index;
}

/*
================
idList<type>::RemoveIndex

Removes the element at the specified index and moves all data following the
element down to fill in the gap. The number of elements in the list is reduced
by one.  Returns false if the index is outside the bounds of the list. Note that
the element is not destroyed, so any memory used by it may not be freed until
the destruction of the list.
================
*/
template<class type>
ID_INLINE bool idList<type>::RemoveIndex( int index ) {
	assert( list != nullptr );
	assert( index >= 0 );
	assert( index < num );

	if ( ( index < 0 ) || ( index >= num ) ) {
		return false;
	}

	std::move( list + index + 1, list + num, list + index );
	num--;

	return true;
}

/*
================
idList<type>::Remove

Removes the element if it is found within the list and moves all data following
the element down to fill in the gap. The number of elements in the list is
reduced by one.  Returns false if the data is not found in the list.  Note that
the element is not destroyed, so any memory used by it may not be freed until
the destruction of the list.
================
*/
template<class type>
ID_INLINE bool idList<type>::Remove( type const &obj ) {
	const int index = FindIndex( obj );

	return index >= 0 && RemoveIndex( index );
}

/*
================
idList<type>::Sort

Sorts the list using the supplied comparison function. Elements that compare
equal keep their order.  Note that the data is merely moved around the list, so
any pointers to data within the list may no longer be valid.
================
*/
template<class type>
ID_INLINE void idList<type>::Sort( cmp_t *compare ) {
	idSort( list, num, compare );
}

/*
================
idList<type>::SortSubSection

Sorts a subsection of the list, both ends included.
================
*/
template<class type>
ID_INLINE void idList<type>::SortSubSection(
	int startIndex, int endIndex, cmp_t *compare ) {
	startIndex = Max( startIndex, 0 );
	endIndex = Min( endIndex, num - 1 );

	if ( startIndex < endIndex ) {
		idSort( list + startIndex, endIndex - startIndex + 1, compare );
	}
}

/*
================
idList<type>::Swap

Swaps the contents of two lists
================
*/
template<class type>
ID_INLINE void idList<type>::Swap( idList<type> &other ) noexcept {
	idSwap( num, other.num );
	idSwap( size, other.size );
	idSwap( granularity, other.granularity );
	idSwap( list, other.list );
}
