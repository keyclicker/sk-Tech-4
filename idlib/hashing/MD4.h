#pragma once

/*
==============================================================================

    Calculates a checksum for a block of data
    using the MD4 message-digest algorithm.

==============================================================================
*/

unsigned int MD4_BlockChecksum( const void *data, int length );
