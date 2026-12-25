// SPDX-License-Identifier: GPL-3.0-or-later

#pragma once

#include "EditOperation.h"

/*
==============================================================================

    The operations that there are, one function and one file per noun

==============================================================================
*/

void Asset_AddOperations( idEditOperationTable &table );
void Brush_AddOperations( idEditOperationTable &table );
void Class_AddOperations( idEditOperationTable &table );
void Decl_AddOperations( idEditOperationTable &table );
void Engine_AddOperations( idEditOperationTable &table );
void Entity_AddOperations( idEditOperationTable &table );
void File_AddOperations( idEditOperationTable &table );
void Game_AddOperations( idEditOperationTable &table );
void Image_AddOperations( idEditOperationTable &table );
void Map_AddOperations( idEditOperationTable &table );
void Model_AddOperations( idEditOperationTable &table );
void Patch_AddOperations( idEditOperationTable &table );
void Project_AddOperations( idEditOperationTable &table );
void Sound_AddOperations( idEditOperationTable &table );
void Test_AddOperations( idEditOperationTable &table );
void Texture_AddOperations( idEditOperationTable &table );

ID_INLINE idEditOperationTable EditOperations_All() {
	idEditOperationTable table;

	Project_AddOperations( table );
	File_AddOperations( table );
	Decl_AddOperations( table );
	Class_AddOperations( table );
	Asset_AddOperations( table );
	Image_AddOperations( table );
	Model_AddOperations( table );
	Sound_AddOperations( table );
	Map_AddOperations( table );
	Entity_AddOperations( table );
	Brush_AddOperations( table );
	Patch_AddOperations( table );
	Texture_AddOperations( table );
	Game_AddOperations( table );
	Test_AddOperations( table );
	Engine_AddOperations( table );
	return table;
}
