// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "EditOperation.h"

/*
==============================================================================

    The operations that there are, one function and one file per noun

==============================================================================
*/

void Engine_AddOperations( idEditOperationTable &table );
void File_AddOperations( idEditOperationTable &table );
void Project_AddOperations( idEditOperationTable &table );

ID_INLINE idEditOperationTable EditOperations_All() {
	idEditOperationTable table;

	Project_AddOperations( table );
	File_AddOperations( table );
	Engine_AddOperations( table );
	return table;
}
