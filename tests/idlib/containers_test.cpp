#include "../../idlib/precompiled.h"

#include "../Test.h"

#include <iterator>
#include <numeric>

/*
==============================================================================

    Containers

    The order of the elements and the sizes are pinned: saved games, demos
    and network messages are written by walking these.

==============================================================================
*/

TEST( containers, List ) {
	idList<int> list;

	CHECK_EQ( list.GetGranularity(), 16 );
	CHECK_EQ( list.NumAllocated(), 0 );
	CHECK( list.Ptr() == nullptr );

	// the first element allocates a whole step
	CHECK_EQ( list.Append( 30 ), 0 );
	CHECK_EQ( list.NumAllocated(), 16 );
	CHECK_EQ( list.Append( 10 ), 1 );
	CHECK_EQ( list.AddUnique( 30 ), 0 );
	CHECK_EQ( list.AddUnique( 20 ), 2 );
	CHECK_EQ( list.Num(), 3 );

	// an index out of range goes to the nearest end
	CHECK_EQ( list.Insert( 5, -4 ), 0 );
	CHECK_EQ( list.Insert( 99, 100 ), 4 );
	CHECK_EQ( list.Insert( 7, 1 ), 1 );

	static const int inserted[] = { 5, 7, 30, 10, 20, 99 };
	CHECK_EQ( list.Num(), 6 );
	CHECK( memcmp( list.Ptr(), inserted, sizeof( inserted ) ) == 0 );

	CHECK_EQ( list.FindIndex( 10 ), 3 );
	CHECK_EQ( list.FindIndex( 11 ), -1 );
	CHECK( list.Find( 10 ) == &list[3] );
	CHECK( list.Find( 11 ) == nullptr );
	CHECK_EQ( list.IndexOf( &list[4] ), 4 );

	// removal keeps the order and the memory
	CHECK( list.Remove( 30 ) );
	CHECK( !list.Remove( 30 ) );
	CHECK( list.RemoveIndex( 0 ) );
	CHECK_EQ( list.Num(), 4 );
	CHECK_EQ( list.NumAllocated(), 16 );
	CHECK_EQ( list[0], 7 );

	list.Sort();
	static const int sorted[] = { 7, 10, 20, 99 };
	CHECK( memcmp( list.Ptr(), sorted, sizeof( sorted ) ) == 0 );
}

TEST( containers, ListSizes ) {
	idList<int> list( 4 );

	for ( int i = 0; i < 9; i++ ) {
		list.Append( i );
	}
	CHECK_EQ( list.NumAllocated(), 12 );
	CHECK_EQ( list.Allocated(), 12 * sizeof( int ) );
	CHECK_EQ( list.MemoryUsed(), 9 * sizeof( int ) );
	CHECK_EQ( list.Size(), sizeof( list ) + list.Allocated() );

	list.SetGranularity( 5 );
	CHECK_EQ( list.NumAllocated(), 10 );

	list.Condense();
	CHECK_EQ( list.NumAllocated(), 9 );

	// without the resize the memory stays, and what is in it
	list.SetNum( 2, false );
	CHECK_EQ( list.NumAllocated(), 9 );
	list.SetNum( 9, false );
	CHECK_EQ( list[8], 8 );
	list.SetNum( 3 );
	CHECK_EQ( list.NumAllocated(), 3 );

	list.AssureSize( 6 );
	CHECK_EQ( list.Num(), 6 );
	CHECK_EQ( list.NumAllocated(), 10 );

	list.AssureSize( 12, -1 );
	CHECK_EQ( list.Num(), 12 );
	CHECK_EQ( list.NumAllocated(), 15 );
	CHECK_EQ( list[11], -1 );

	idList<int> copy( list );
	CHECK_EQ( copy.NumAllocated(), 15 );
	CHECK_EQ( copy.GetGranularity(), 5 );
	CHECK_EQ( copy[2], 2 );

	idList<int> other;
	other.Append( 77 );
	copy.Swap( other );
	CHECK_EQ( copy.Num(), 1 );
	CHECK_EQ( other.Num(), 12 );

	// appending a list returns the new count, not an index
	CHECK_EQ( copy.Append( other ), 13 );

	list.SetNum( 0 );
	CHECK( list.Ptr() == nullptr );
}

// new memory has zeros in it, it used to have what was there before
TEST( containers, ListIsInitialized ) {
	idList<int> list;

	list.AssureSize( 100 );
	for ( const int value : list ) {
		CHECK_EQ( value, 0 );
	}
	CHECK_EQ( list.Alloc(), 0 );

	idList<int *> pointers;
	pointers.SetNum( 40 );
	CHECK_EQ( pointers.FindNull(), 0 );
}

// an element of the list itself is a value like any other
TEST( containers, ListOwnElements ) {
	const idStr name( "a string that does not fit into the idStr itself" );
	idStrList   list( 1 );

	list.Append( name );
	for ( int i = 0; i < 5; i++ ) {
		list.Append( list[0] );
	}
	list.Insert( list[5], 0 );
	list.AssureSize( 20, list[0] );

	for ( const idStr &string : list ) {
		CHECK_EQ( string, name );
	}

	// the elements move, and take the inserted one along
	idList<int> numbers;
	for ( const int value : { 1, 2, 3 } ) {
		numbers.Append( value );
	}
	numbers.Insert( numbers[2], 0 );
	CHECK_EQ( numbers[0], 3 );

	const idList<int> &self = numbers;
	numbers = self;
	CHECK_EQ( numbers.Num(), 4 );
	CHECK_EQ( numbers.Append( self ), 8 );
	CHECK_EQ( numbers[7], 3 );
}

// commands that wait for the next frame are in a list like this
TEST( containers, ListOfCommands ) {
	idList<idCmdArgs> commands;

	for ( const char *text : { "exec a.cfg", "map test", "vid_restart" } ) {
		commands.Append( idCmdArgs( text, false ) );
	}
	commands.RemoveIndex( 0 );
	CHECK_EQ( commands[0].Argv( 0 ), "map" );
	CHECK_EQ( commands[0].Argv( 1 ), "test" );
	CHECK_EQ( commands[1].Argv( 0 ), "vid_restart" );
}

TEST( containers, ListMove ) {
	idList<int> list( 4 );
	list.Append( 7 );

	const int  *memory = list.Ptr();
	idList<int> moved( std::move( list ) );
	CHECK( moved.Ptr() == memory );
	CHECK_EQ( moved.GetGranularity(), 4 );

	idList<int> assigned;
	assigned.Append( 1 );
	assigned = std::move( moved );
	CHECK( assigned.Ptr() == memory );
	CHECK_EQ( assigned.Num(), 1 );
}

// equal elements keep their order, whatever the C library
TEST( containers, ListSortIsStable ) {
	idList<idVec2> list;

	for ( int i = 0; i < 1000; i++ ) {
		list.Append( idVec2(
			static_cast<float>( ( i * 37 ) % 10 ), static_cast<float>( i ) ) );
	}
	list.Sort( []( const idVec2 *a, const idVec2 *b ) {
		return static_cast<int>( a->x - b->x );
	} );

	for ( int i = 1; i < list.Num(); i++ ) {
		CHECK( list[i - 1].x < list[i].x
			|| ( list[i - 1].x == list[i].x && list[i - 1].y < list[i].y ) );
	}
}

// structs with a list in them are cleared with memset
TEST( containers, ListOfZeros ) {
	alignas( idList<int> ) byte memory[sizeof( idList<int> )] = {};
	idList<int> *list = reinterpret_cast<idList<int> *>( memory );

	CHECK_EQ( list->Append( 5 ), 0 );
	CHECK_EQ( list->GetGranularity(), 16 );
	CHECK_EQ( list->NumAllocated(), 16 );
	list->Clear();
}

TEST( containers, ListSubSection ) {
	idList<int> list;

	for ( const int value : { 9, 8, 7, 6, 5, 4 } ) {
		list.Append( value );
	}

	list.SortSubSection( 1, 3 );
	static const int middle[] = { 9, 6, 7, 8, 5, 4 };
	CHECK( memcmp( list.Ptr(), middle, sizeof( middle ) ) == 0 );

	list.SortSubSection( -5, 100 );
	static const int all[] = { 4, 5, 6, 7, 8, 9 };
	CHECK( memcmp( list.Ptr(), all, sizeof( all ) ) == 0 );
}

TEST( containers, ListOfPointers ) {
	idList<int *> list;

	list.AssureSizeAlloc( 3, idListNewElement<int> );
	CHECK_EQ( list.Num(), 3 );
	CHECK_EQ( list.NumAllocated(), 16 );
	CHECK_EQ( list.FindNull(), -1 );

	// the allocator fills the whole step, not only what was asked for
	list.SetNum( 16, false );
	CHECK_EQ( list.FindNull(), -1 );

	list.DeleteContents( false );
	CHECK_EQ( list.Num(), 16 );
	CHECK_EQ( list.FindNull(), 0 );

	list.DeleteContents( true );
	CHECK_EQ( list.Num(), 0 );
}

TEST( containers, StaticList ) {
	idStaticList<int, 4> list;

	CHECK_EQ( list.Max(), 4 );
	CHECK_EQ( list.Append( 3 ), 0 );
	CHECK_EQ( list.Insert( 1, 0 ), 0 );
	CHECK_EQ( list.Insert( 2, 1 ), 1 );
	CHECK_EQ( list.AddUnique( 3 ), 2 );

	idStaticList<int, 4> more( list );
	CHECK_EQ( more.Num(), 3 );

	// takes what fits
	CHECK_EQ( list.Append( more ), 4 );
	CHECK_EQ( list[3], 1 );
	CHECK( list.Alloc() == nullptr );

	CHECK( list.Remove( 2 ) );
	CHECK_EQ( list.FindIndex( 3 ), 1 );
	*list.Alloc() = 50;
	CHECK_EQ( list[3], 50 );

	list.Swap( more );
	CHECK_EQ( list.Num(), 3 );
	CHECK_EQ( more.Num(), 4 );

	list.Clear();
	CHECK_EQ( list.Num(), 0 );
}

TEST( containers, StaticListOfPointers ) {
	idStaticList<int *, 8> list;

	// what is behind the last element was never set
	memset( list.Ptr(), 0xCD, 8 * sizeof( int * ) );
	list.Append( new int( 1 ) );
	list.Append( new int( 2 ) );

	int sum = 0;
	for ( const int *value : list ) {
		sum += *value;
	}
	CHECK_EQ( sum, 3 );
	CHECK_EQ( list.Size(), sizeof( list ) );

	list.DeleteContents( false );
	CHECK_EQ( list.Num(), 2 );
	CHECK_EQ( list.FindNull(), 0 );
}

TEST( containers, StrList ) {
	idStrList list;

	for ( const char *name : { "beta", "Alpha", "gamma", "alphb", "Beta2" } ) {
		list.Append( name );
	}

	// case does not matter
	list.Sort();
	static const char *const sorted[] = {
		"Alpha",
		"alphb",
		"beta",
		"Beta2",
		"gamma",
	};
	for ( int i = 0; i < list.Num(); i++ ) {
		CHECK_EQ( list[i], sorted[i] );
	}
	CHECK_EQ( list.GetGranularity(), 16 );

	idStrList part;
	for ( const char *name : { "d", "c", "b", "a" } ) {
		part.Append( name );
	}
	part.SortSubSection( 0, 2 );
	CHECK( part[0] == "b" && part[1] == "c" && part[2] == "d" );
	CHECK( part[3] == "a" );
}

// the order of files in a folder, a folder's files come after its subfolders
TEST( containers, StrListPaths ) {
	idStrList list;

	for ( const char *name : { "maps/b.map", "maps/game/x.map", "a.txt",
			  "Maps/a.map", "maps\\game\\a.map" } ) {
		list.Append( name );
	}

	idStrListSortPaths( list );
	static const char *const sorted[] = {
		"maps\\game\\a.map",
		"maps/game/x.map",
		"Maps/a.map",
		"maps/b.map",
		"a.txt",
	};
	for ( int i = 0; i < list.Num(); i++ ) {
		CHECK_EQ( list[i], sorted[i] );
	}
}

TEST( containers, StrPool ) {
	idStrPool pool;

	const idPoolStr *a = pool.AllocString( "text" );
	const idPoolStr *b = pool.AllocString( "text" );
	const idPoolStr *upper = pool.AllocString( "TEXT" );

	CHECK( a == b );
	CHECK( a != upper );
	CHECK( a->GetPool() == &pool );
	CHECK_EQ( pool.Num(), 2 );

	// a string lives as long as its last user
	pool.FreeString( a );
	CHECK_EQ( pool.Num(), 2 );
	CHECK( pool.CopyString( b ) == b );
	pool.FreeString( b );
	pool.FreeString( b );
	CHECK_EQ( pool.Num(), 1 );

	// a copy into another pool is another string
	idStrPool other;
	other.SetCaseSensitive( false );
	const idPoolStr *copy = other.CopyString( upper );
	CHECK( copy != upper );

	// the first spelling stays
	CHECK( other.AllocString( "Text" ) == copy );
	CHECK_EQ( copy->c_str(), "TEXT" );

	pool.Clear();
	other.Clear();
	CHECK_EQ( pool.Num(), 0 );
}

/*
================
HashChain

The indexes stored under a key, in the order a lookup sees them
================
*/
static idStr HashChain( const idHashIndex &hash, int key ) {
	idStr chain;

	for ( int i = hash.First( key ); i != -1; i = hash.Next( i ) ) {
		chain += va( "%d ", i );
	}
	return chain;
}

TEST( containers, HashIndexChains ) {
	idHashIndex hash( 8, 4 );

	// nothing is allocated until the first index
	CHECK_EQ( hash.First( 3 ), -1 );
	CHECK_EQ( hash.GetHashSize(), 8 );
	CHECK_EQ( hash.GetIndexSize(), 4 );

	hash.SetGranularity( 8 );
	hash.Add( 3, 0 );
	hash.Add( 11, 1 );
	hash.Add( 4, 2 );
	hash.Add( 3, 3 );
	hash.Add( 3, 4 );
	CHECK_EQ( hash.GetIndexSize(), 8 );

	// the last one in is the first one out, 11 is 3 in a table of 8
	CHECK_EQ( HashChain( hash, 3 ), "4 3 1 0 " );
	CHECK_EQ( HashChain( hash, 4 ), "2 " );

	hash.Remove( 3, 1 );
	CHECK_EQ( HashChain( hash, 3 ), "4 3 0 " );

	// these two move the indexes above, for a list that did the same
	hash.InsertIndex( 3, 1 );
	CHECK_EQ( HashChain( hash, 3 ), "1 5 4 0 " );
	CHECK_EQ( HashChain( hash, 4 ), "3 " );

	hash.RemoveIndex( 3, 0 );
	CHECK_EQ( HashChain( hash, 3 ), "0 4 3 " );
	CHECK_EQ( HashChain( hash, 4 ), "2 " );

	idHashIndex copy;
	copy = hash;
	hash.Clear();
	CHECK_EQ( HashChain( hash, 3 ), "" );
	CHECK_EQ( HashChain( copy, 3 ), "0 4 3 " );

	hash.Free();
	CHECK_EQ( hash.GetHashSize(), 8 );
	CHECK_EQ( hash.GetSpread(), 100 );
}

TEST( containers, HashIndexCopies ) {
	idHashIndex hash( 8, 4 );
	hash.Add( 3, 0 );
	hash.Add( 3, 1 );

	// each has its own memory
	idHashIndex copy( hash );
	hash.Remove( 3, 1 );
	CHECK_EQ( HashChain( copy, 3 ), "1 0 " );

	idHashIndex moved( std::move( copy ) );
	CHECK_EQ( HashChain( moved, 3 ), "1 0 " );
	hash = std::move( moved );
	CHECK_EQ( HashChain( hash, 3 ), "1 0 " );

	const idHashIndex &self = hash;
	hash = self;
	CHECK_EQ( HashChain( hash, 3 ), "1 0 " );

	const idHashIndex empty( 8, 4 );
	hash = empty;
	CHECK_EQ( HashChain( hash, 3 ), "" );

	// a new size counts for the keys at once, not after the first index
	hash.Clear( 4096, 16 );
	CHECK_EQ( hash.GenerateKey( 1000, 3000 ), 4000 );
}

TEST( containers, HashIndexKeys ) {
	const idHashIndex hash( 1024, 16 );

	CHECK_EQ(
		hash.GenerateKey( "classname" ), idStr::Hash( "classname" ) & 1023 );
	CHECK_EQ( hash.GenerateKey( "ClassName", false ),
		hash.GenerateKey( "classname" ) );
	CHECK_EQ( hash.GenerateKey( idVec3( 1.9f, -3.2f, 100.0f ) ), 98 );
	CHECK_EQ( hash.GenerateKey( 1000, 30 ), 6 );
}

TEST( containers, HashTable ) {
	idHashTable<int> table( 4 );

	for ( int i = 0; i < 26; i++ ) {
		int value = i;
		table.Set( va( "%c", 'a' + ( i * 7 ) % 26 ), value );
	}
	CHECK_EQ( table.Num(), 26 );

	int value = 100;
	table.Set( "c", value );
	CHECK_EQ( table.Num(), 26 );

	int *found;
	CHECK( table.Get( "c", &found ) && *found == 100 );
	CHECK( !table.Get( "C", &found ) && found == nullptr );
	CHECK( table.Get( "z" ) );

	// walks the buckets, each one sorted by key
	idStr                  order;
	const idHashTable<int> copy( table );
	for ( int i = 0; i < copy.Num(); i++ ) {
		order += va( "%d ", *copy.GetIndex( i ) );
	}
	CHECK_EQ( order,
		"19 1 9 17 25 7 100 12 20 2 10 18 15 23 5 13 21 "
		"3 11 0 8 16 24 6 14 22 " );

	CHECK( table.Remove( "a" ) );
	CHECK( !table.Remove( "a" ) );
	CHECK_EQ( table.Num(), 25 );
	CHECK_EQ( copy.Num(), 26 );

	table = copy;
	CHECK_EQ( table.Num(), 26 );
	CHECK( table.Get( "a", &found ) && *found == 0 );

	table.Clear();
	CHECK_EQ( table.Num(), 0 );
}

struct testNode_t {
	int                     number = 0;
	testNode_t             *next = nullptr;
	idLinkList<testNode_t>  link;
	idHierarchy<testNode_t> node;
};

/*
================
LinkOrder
================
*/
static idStr LinkOrder( const idLinkList<testNode_t> &list ) {
	idStr order;

	for ( testNode_t *n = list.Next(); n; n = n->link.Next() ) {
		order += va( "%d ", n->number );
	}
	return order;
}

TEST( containers, LinkList ) {
	idLinkList<testNode_t> list;
	testNode_t             nodes[4];

	for ( int i = 0; i < 4; i++ ) {
		nodes[i].number = i;
		nodes[i].link.SetOwner( &nodes[i] );
	}
	CHECK( list.IsListEmpty() );

	nodes[0].link.AddToEnd( list );
	nodes[1].link.AddToEnd( list );
	nodes[2].link.AddToFront( list );
	nodes[3].link.InsertBefore( nodes[1].link );
	CHECK_EQ( LinkOrder( list ), "2 0 3 1 " );
	CHECK_EQ( list.Num(), 4 );
	CHECK( nodes[3].link.InList() );
	CHECK( nodes[3].link.ListHead() == &list );
	CHECK( nodes[2].link.Prev() == nullptr );
	CHECK( list.Prev() == &nodes[1] );

	// moves a node that is in the list already
	nodes[2].link.InsertAfter( nodes[1].link );
	CHECK_EQ( LinkOrder( list ), "0 3 1 2 " );

	nodes[3].link.Remove();
	CHECK_EQ( LinkOrder( list ), "0 1 2 " );

	idStr order;
	for ( const testNode_t *node : list ) {
		order += va( "%d ", node->number );
	}
	CHECK_EQ( order, LinkOrder( list ) );
	CHECK( !nodes[3].link.InList() );

	list.Clear();
	CHECK( list.IsListEmpty() );
	CHECK( !nodes[0].link.InList() );
}

TEST( containers, Hierarchy ) {
	testNode_t n[6];

	for ( int i = 0; i < 6; i++ ) {
		n[i].number = i;
		n[i].node.SetOwner( &n[i] );
	}

	// 0 has 2 and 1, 1 has 4, 5 and 3. A new child goes first
	n[1].node.ParentTo( n[0].node );
	n[2].node.ParentTo( n[0].node );
	n[3].node.ParentTo( n[1].node );
	n[4].node.ParentTo( n[1].node );
	n[5].node.MakeSiblingAfter( n[4].node );

	idStr order;
	for ( testNode_t *i = &n[0]; i; i = i->node.GetNext() ) {
		order += va( "%d ", i->number );
	}
	CHECK_EQ( order, "0 2 1 4 5 3 " );

	order.Empty();
	for ( testNode_t *i = n[0].node.GetNextLeaf(); i;
		i = i->node.GetNextLeaf() ) {
		order += va( "%d ", i->number );
	}
	CHECK_EQ( order, "2 4 5 3 " );

	CHECK( n[3].node.ParentedBy( n[0].node ) );
	CHECK( !n[3].node.ParentedBy( n[2].node ) );
	CHECK( n[3].node.GetPriorSibling() == &n[5] );
	CHECK( n[5].node.GetSibling() == &n[3] );

	// the children go to the parent, in reverse
	n[1].node.RemoveFromHierarchy();
	CHECK( n[1].node.GetParent() == nullptr );
	order.Empty();
	for ( testNode_t *i = &n[0]; i; i = i->node.GetNext() ) {
		order += va( "%d ", i->number );
	}
	CHECK_EQ( order, "0 3 5 4 2 " );
}

TEST( containers, Queue ) {
	idQueue( testNode_t, next ) queue;
	testNode_t n[3];

	CHECK( queue.Get() == nullptr );

	for ( testNode_t &node : n ) {
		queue.Add( &node );
	}
	for ( testNode_t &node : n ) {
		CHECK( queue.Get() == &node );
		CHECK( node.next == nullptr );
	}
	CHECK( queue.Get() == nullptr );
}

TEST( containers, DynamicAlloc ) {
	idDynamicAlloc<int> allocator;

	CHECK( allocator.Alloc( 0 ) == nullptr );

	int *numbers = allocator.Alloc( 5 );
	CHECK_EQ( reinterpret_cast<intptr_t>( numbers ) & 15, 0 );
	std::iota( numbers, numbers + 5, 1 );

	numbers = allocator.Resize( numbers, 1000 );
	CHECK_EQ( reinterpret_cast<intptr_t>( numbers ) & 15, 0 );
	CHECK_EQ( numbers[0], 1 );
	CHECK_EQ( numbers[4], 5 );
	CHECK_EQ( allocator.GetNumUsedBlocks(), 1 );
	CHECK_EQ( allocator.GetUsedBlockMemory(), 1000 * sizeof( int ) );

	numbers = allocator.Resize( numbers, 2 );
	CHECK_EQ( numbers[1], 2 );

	CHECK( allocator.Resize( numbers, 0 ) == nullptr );
	CHECK_EQ( allocator.GetNumUsedBlocks(), 0 );
	CHECK_EQ( allocator.GetUsedBlockMemory(), 0u );
}

TEST( containers, MemoryStats ) {
	memoryStats_t before, during, after;

	Mem_GetStats( before );
	void *block = Mem_Alloc( 100 );
	void *aligned = Mem_Alloc16( 1000 );
	Mem_GetStats( during );
	Mem_Free( block );
	Mem_Free16( aligned );
	Mem_GetStats( after );

	CHECK_EQ( during.num, before.num + 2 );
	CHECK( during.totalSize >= before.totalSize + 1100 );
	CHECK_EQ( after.num, before.num );
	CHECK_EQ( after.totalSize, before.totalSize );
	CHECK( Mem_Alloc( 0 ) == nullptr );
}

TEST( containers, BinSearch ) {
	static const int sorted[] = { 1, 3, 3, 3, 5, 9 };
	const int        num = std::size( sorted );

	// the last one below, or 0
	CHECK_EQ( idBinSearch_Less( sorted, num, 5 ), 3 );
	CHECK_EQ( idBinSearch_Less( sorted, num, 0 ), 0 );
	CHECK_EQ( idBinSearch_LessEqual( sorted, num, 3 ), 3 );
	CHECK_EQ( idBinSearch_LessEqual( sorted, num, 100 ), 5 );

	// the first one above, or one past the end
	CHECK_EQ( idBinSearch_Greater( sorted, num, 3 ), 4 );
	CHECK_EQ( idBinSearch_Greater( sorted, num, 9 ), 6 );
	CHECK_EQ( idBinSearch_GreaterEqual( sorted, num, 3 ), 1 );
	CHECK_EQ( idBinSearch_GreaterEqual( sorted, num, 4 ), 4 );
	CHECK_EQ( idBinSearch_GreaterEqual( sorted, 0, 4 ), 0 );
}

TEST( containers, VectorSet ) {
	idVectorSet<idVec3, 3> set( idVec3( -64.0f, -64.0f, -64.0f ),
		idVec3( 64.0f, 64.0f, 64.0f ), 16, 32 );

	CHECK_EQ( set.FindVector( idVec3( 1.0f, 2.0f, 3.0f ), 0.1f ), 0 );
	CHECK_EQ( set.FindVector( idVec3( 8.0f, 0.0f, 0.0f ), 0.1f ), 1 );
	CHECK_EQ( set.FindVector( idVec3( 1.05f, 2.0f, 2.95f ), 0.1f ), 0 );
	CHECK_EQ( set.FindVector( idVec3( 1.2f, 2.0f, 3.0f ), 0.1f ), 2 );

	// across the side of a box
	CHECK_EQ( set.FindVector( idVec3( 7.95f, 0.0f, -0.05f ), 0.1f ), 1 );
	CHECK_EQ( set.Num(), 3 );

	const idVec3 points[] = {
		idVec3( 1.0f, 1.0f, 1.0f ),
		idVec3( 2.0f, 2.0f, 2.0f ),
		idVec3( 1.0f, 1.0f, 1.01f ),
	};
	idVectorSubset<idVec3, 3> subset(
		idVec3( -4.0f, -4.0f, -4.0f ), idVec3( 4.0f, 4.0f, 4.0f ), 8, 8 );
	CHECK_EQ( subset.FindVector( points, 0, 0.1f ), 0 );
	CHECK_EQ( subset.FindVector( points, 1, 0.1f ), 1 );
	CHECK_EQ( subset.FindVector( points, 2, 0.1f ), 0 );
	subset.Clear();
	CHECK_EQ( subset.FindVector( points, 2, 0.1f ), 2 );
	CHECK_EQ( subset.Size(), sizeof( subset ) + subset.Allocated() );

	// without bounds yet
	idVectorSet<idVec3, 3> late;
	late.Init(
		idVec3( -4.0f, -4.0f, -4.0f ), idVec3( 4.0f, 4.0f, 4.0f ), 8, 8 );
	CHECK_EQ( late.FindVector( points[0], 0.1f ), 0 );
}

// planes come in pairs, the axial one that points up first
TEST( containers, PlaneSet ) {
	idPlaneSet set;

	CHECK_EQ(
		set.FindPlane( idPlane( 0.0f, 0.0f, 1.0f, -8.0f ), 0.001f, 0.01f ), 0 );
	CHECK_EQ(
		set.FindPlane( idPlane( 0.0f, 0.0f, -1.0f, 8.0f ), 0.001f, 0.01f ), 1 );
	CHECK_EQ(
		set.FindPlane( idPlane( -1.0f, 0.0f, 0.0f, 8.0f ), 0.001f, 0.01f ), 3 );
	CHECK_EQ(
		set.FindPlane( idPlane( -0.6f, 0.8f, 0.0f, 8.0f ), 0.001f, 0.01f ), 4 );
	CHECK_EQ(
		set.FindPlane( idPlane( 0.0f, 0.0f, 1.0f, -7.995f ), 0.001f, 0.01f ),
		0 );
	CHECK_EQ( set.Num(), 6 );
	CHECK_EQ( set[2][0], 1.0f );
}
