#pragma once

/*
==============================================================================

    Calculates a checksum for a block of data
    using the MD5 message-digest algorithm.

==============================================================================
*/

unsigned int MD5_BlockChecksum( const void *data, int length );
