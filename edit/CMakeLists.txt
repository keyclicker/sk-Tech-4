# The editing API: operations on projects and content, for sk4, the editor and
# scripts. See docs/cli.md.
#
# A library on top of the engine, which doesn't know it. The executable brings
# the engine, a test what stands in for it.

add_library( edit STATIC
	BrushOperations.cpp
	EditBatch.cpp
	EditDiff.cpp
	EditDocument.cpp
	EditDocuments.cpp
	EditAssets.cpp
	EditDeclCheck.cpp
	EditDeclFile.cpp
	EditDecls.cpp
	EditError.cpp
	EditFiles.cpp
	EditGame.cpp
	EditGameCheck.cpp
	EditGameOutput.cpp
	EditHelper.cpp
	EditHistory.cpp
	EditIngredients.cpp
	EditLiveGame.cpp
	EditMap.cpp
	EditMapChanges.cpp
	EditMapCheck.cpp
	EditMapCompile.cpp
	EditMapGeometry.cpp
	EditMapParser.cpp
	EditMapQuery.cpp
	EditMedia.cpp
	EditModels.cpp
	EditOperation.cpp
	EditPatchShape.cpp
	EditPreviewer.cpp
	EditPrimitive.cpp
	EditProject.cpp
	EditRecovery.cpp
	EditReferences.cpp
	EditSession.cpp
	EditShape.cpp
	EditTest.cpp
	EditText.cpp
	EditTexture.cpp
	EditTransform.cpp
	AssetOperations.cpp
	AssetPictures.cpp
	AssetPlacement.cpp
	ClassOperations.cpp
	DeclOperations.cpp
	EngineOperations.cpp
	EntityOperations.cpp
	FileOperations.cpp
	GameOperations.cpp
	ImageOperations.cpp
	ListParms.cpp
	MapOperations.cpp
	MapParms.cpp
	ModelOperations.cpp
	PatchOperations.cpp
	ProjectOperations.cpp
	SoundOperations.cpp
	TestOperations.cpp
	TextureOperations.cpp
)
target_link_libraries( edit PUBLIC idlib sys-channel )

if( EMSCRIPTEN )
	target_sources( edit PRIVATE ../sys/web/web_process.cpp )
else()
	target_sources( edit PRIVATE ../sys/linux/process.cpp )
endif()
