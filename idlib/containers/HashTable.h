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

    General hash table. Slower than idHashIndex but it can also be used for
    linked lists and other data structures than just indexes or arrays.

==============================================================================
*/

template<class Type>
class idHashTable {
public:
	idHashTable( int newtablesize = 256 );
	idHashTable( const idHashTable<Type> &map );
	~idHashTable();

	idHashTable<Type> &operator=( const idHashTable<Type> &map );

	// returns total size of allocated memory
	size_t Allocated() const;
	// returns total size of allocated memory including size of hash table type
	size_t Size() const;

	void Set( const char *key, Type &value );
	bool Get( const char *key, Type **value = nullptr ) const;
	bool Remove( const char *key );

	void Clear();
	void DeleteContents();

	// the entire contents can be itterated over, but note that the
	// exact index for a given element may change when new elements are added
	int Num() const;
	Type *GetIndex( int index ) const;

private:
	struct hashnode_s {
		idStr       key;
		Type        value;
		hashnode_s *next;

		hashnode_s( const idStr &k, Type v, hashnode_s *n )
			: key( k ), value( std::move( v ) ), next( n ) {}
		hashnode_s( const char *k, const Type &v, hashnode_s *n )
			: key( k ), value( v ), next( n ) {}
	};

	hashnode_s **heads;

	int tablesize;
	int numentries;
	int tablesizemask;

	int GetHash( const char *key ) const;
};

/*
================
idHashTable<Type>::idHashTable
================
*/
template<class Type>
ID_INLINE idHashTable<Type>::idHashTable( int newtablesize ) {
	assert( idMath::IsPowerOfTwo( newtablesize ) );

	tablesize = newtablesize;
	assert( tablesize > 0 );

	heads = new hashnode_s *[tablesize];
	memset( heads, 0, sizeof( *heads ) * tablesize );

	numentries = 0;

	tablesizemask = tablesize - 1;
}

/*
================
idHashTable<Type>::idHashTable
================
*/
template<class Type>
ID_INLINE idHashTable<Type>::idHashTable( const idHashTable<Type> &map ) {
	int          i;
	hashnode_s  *node;
	hashnode_s **prev;

	assert( map.tablesize > 0 );

	tablesize = map.tablesize;
	heads = new hashnode_s *[tablesize];
	numentries = map.numentries;
	tablesizemask = map.tablesizemask;

	for ( i = 0; i < tablesize; i++ ) {
		if ( !map.heads[i] ) {
			heads[i] = nullptr;
			continue;
		}

		prev = &heads[i];
		for ( node = map.heads[i]; node != nullptr; node = node->next ) {
			*prev = new hashnode_s( node->key, node->value, nullptr );
			prev = &( *prev )->next;
		}
	}
}

/*
================
idHashTable<Type>::~idHashTable<Type>
================
*/
template<class Type>
ID_INLINE idHashTable<Type>::~idHashTable() {
	Clear();
	delete[] heads;
}

/*
================
idHashTable<Type>::operator=
================
*/
template<class Type>
ID_INLINE idHashTable<Type> &idHashTable<Type>::operator=(
	const idHashTable<Type> &map ) {
	idHashTable<Type> copy( map );

	idSwap( heads, copy.heads );
	idSwap( tablesize, copy.tablesize );
	idSwap( numentries, copy.numentries );
	idSwap( tablesizemask, copy.tablesizemask );

	return *this;
}

/*
================
idHashTable<Type>::Allocated
================
*/
template<class Type>
ID_INLINE size_t idHashTable<Type>::Allocated() const {
	return sizeof( *heads ) * tablesize + sizeof( hashnode_s ) * numentries;
}

/*
================
idHashTable<Type>::Size
================
*/
template<class Type>
ID_INLINE size_t idHashTable<Type>::Size() const {
	return sizeof( idHashTable<Type> ) + Allocated();
}

/*
================
idHashTable<Type>::GetHash
================
*/
template<class Type>
ID_INLINE int idHashTable<Type>::GetHash( const char *key ) const {
	return ( idStr::Hash( key ) & tablesizemask );
}

/*
================
idHashTable<Type>::Set
================
*/
template<class Type>
ID_INLINE void idHashTable<Type>::Set( const char *key, Type &value ) {
	hashnode_s *node, **nextPtr;
	int         hash, s;

	hash = GetHash( key );
	for ( nextPtr = &( heads[hash] ), node = *nextPtr; node != nullptr;
		nextPtr = &( node->next ), node = *nextPtr ) {
		s = node->key.Cmp( key );
		if ( s == 0 ) {
			node->value = value;
			return;
		}
		if ( s > 0 ) {
			break;
		}
	}

	numentries++;

	*nextPtr = new hashnode_s( key, value, heads[hash] );
	( *nextPtr )->next = node;
}

/*
================
idHashTable<Type>::Get
================
*/
template<class Type>
ID_INLINE bool idHashTable<Type>::Get( const char *key, Type **value ) const {
	hashnode_s *node;
	int         hash, s;

	hash = GetHash( key );
	for ( node = heads[hash]; node != nullptr; node = node->next ) {
		s = node->key.Cmp( key );
		if ( s == 0 ) {
			if ( value ) {
				*value = &node->value;
			}
			return true;
		}
		if ( s > 0 ) {
			break;
		}
	}

	if ( value ) {
		*value = nullptr;
	}

	return false;
}

/*
================
idHashTable<Type>::GetIndex

the entire contents can be itterated over, but note that the
exact index for a given element may change when new elements are added
================
*/
template<class Type>
ID_INLINE Type *idHashTable<Type>::GetIndex( int index ) const {
	hashnode_s *node;
	int         count;
	int         i;

	if ( ( index < 0 ) || ( index >= numentries ) ) {
		assert( 0 );
		return nullptr;
	}

	count = 0;
	for ( i = 0; i < tablesize; i++ ) {
		for ( node = heads[i]; node != nullptr; node = node->next ) {
			if ( count == index ) {
				return &node->value;
			}
			count++;
		}
	}

	return nullptr;
}

/*
================
idHashTable<Type>::Remove
================
*/
template<class Type>
ID_INLINE bool idHashTable<Type>::Remove( const char *key ) {
	hashnode_s **head;
	hashnode_s  *node;
	hashnode_s  *prev;
	int          hash;

	hash = GetHash( key );
	head = &heads[hash];
	if ( *head ) {
		for ( prev = nullptr, node = *head; node != nullptr;
			prev = node, node = node->next ) {
			if ( node->key == key ) {
				if ( prev ) {
					prev->next = node->next;
				} else {
					*head = node->next;
				}

				delete node;
				numentries--;
				return true;
			}
		}
	}

	return false;
}

/*
================
idHashTable<Type>::Clear
================
*/
template<class Type>
ID_INLINE void idHashTable<Type>::Clear() {
	int         i;
	hashnode_s *node;
	hashnode_s *next;

	for ( i = 0; i < tablesize; i++ ) {
		next = heads[i];
		while ( next != nullptr ) {
			node = next;
			next = next->next;
			delete node;
		}

		heads[i] = nullptr;
	}

	numentries = 0;
}

/*
================
idHashTable<Type>::DeleteContents
================
*/
template<class Type>
ID_INLINE void idHashTable<Type>::DeleteContents() {
	int         i;
	hashnode_s *node;
	hashnode_s *next;

	for ( i = 0; i < tablesize; i++ ) {
		next = heads[i];
		while ( next != nullptr ) {
			node = next;
			next = next->next;
			delete node->value;
			delete node;
		}

		heads[i] = nullptr;
	}

	numentries = 0;
}

/*
================
idHashTable<Type>::Num
================
*/
template<class Type>
ID_INLINE int idHashTable<Type>::Num() const {
	return numentries;
}
