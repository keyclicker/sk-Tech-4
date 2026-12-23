// 64-bit and portability fixes from dhewm3, https://github.com/dhewm/dhewm3

#pragma once

/*
==============================================================================

    Calculates a checksum for a block of data
    using the CRC-32.

==============================================================================
*/

void CRC32_InitChecksum( unsigned int &crcvalue );
void CRC32_UpdateChecksum(
	unsigned int &crcvalue, const void *data, int length );
void CRC32_FinishChecksum( unsigned int &crcvalue );
unsigned int CRC32_BlockChecksum( const void *data, int length );
