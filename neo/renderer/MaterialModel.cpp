/*
===========================================================================

Doom 3 GPL Source Code
Copyright (C) 1999-2011 id Software LLC, a ZeniMax Media company.

This file is part of the Doom 3 GPL Source Code ("Doom 3 Source Code").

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

In addition, the Doom 3 Source Code is also subject to certain additional terms. You should have received a copy of these additional terms immediately following the terms and conditions of the GNU General Public License which accompanied the Doom 3 Source Code.  If not, please request a copy in writing from id Software at the address below.

If you have questions concerning this license or the applicable additional terms, you may contact in writing id Software LLC, c/o ZeniMax Media Inc., Suite 120, Rockville, Maryland 20850 USA.

===========================================================================
*/

#include "sys/platform.h"

#include "renderer/tr_local.h"
#include "renderer/MaterialModel.h"
#include "renderer/NVRHI/RenderBackend.h"

// materials keep pointers, so models stay until the program ends
static idList<idMaterialModel *>	materialModels;

/*
================
idMaterialModel::idMaterialModel
================
*/
idMaterialModel::idMaterialModel( void ) {
	index = 0;
	isValid = false;
	isLit = true;
}

/*
================
R_FindMaterialModel
================
*/
const idMaterialModel *R_FindMaterialModel( const char *name ) {
	idStr canonical = name;
	canonical.BackSlashesToSlashes();
	canonical.ToLower();

	for ( int i = 0; i < materialModels.Num(); i++ ) {
		if ( materialModels[i]->name == canonical ) {
			return materialModels[i];
		}
	}

	idMaterialModel *model = new idMaterialModel;
	model->name = canonical;
	model->index = materialModels.Append( model );
	renderBackend.ReadMaterialModel( *model );
	return model;
}

/*
================
R_ReloadMaterialModels
================
*/
void R_ReloadMaterialModels( const idStrList *names ) {
	idList<bool> reloaded;
	int i;

	reloaded.SetNum( materialModels.Num() );
	for ( i = 0; i < materialModels.Num(); i++ ) {
		reloaded[i] = names == NULL || names->FindIndex( materialModels[i]->name ) != -1;
		if ( reloaded[i] && renderBackend.ReadMaterialModel( *materialModels[i] ) ) {
			common->Printf( "Loaded shaders/materials/%s.slang\n", materialModels[i]->name.c_str() );
		}
	}

	// they can have other settings now
	for ( i = 0; i < declManager->GetNumDecls( idMaterial::DeclType() ); i++ ) {
		const idMaterial *material = static_cast<const idMaterial *>( declManager->DeclByIndex( idMaterial::DeclType(), i, false ) );
		if ( material->IsValid() && material->GetModel() != NULL && material->GetModel()->index < reloaded.Num() && reloaded[material->GetModel()->index] ) {
			const_cast<idMaterial *>( material )->Invalidate();
			declManager->DeclByIndex( idMaterial::DeclType(), i, true );
		}
	}
}

/*
================
R_ListMaterialModels_f

With the settings of each model, for writing materials without an editor
================
*/
void R_ListMaterialModels_f( const idCmdArgs &args ) {
	// also those that no material has used yet
	idFileList *files = fileSystem->ListFilesTree( "shaders/materials", ".slang" );
	for ( int i = 0; i < files->GetNumFiles(); i++ ) {
		idStr name = files->GetFile( i );
		name.StripLeadingOnce( "shaders/materials/" );
		name.StripFileExtension();
		R_FindMaterialModel( name );
	}
	fileSystem->FreeFileList( files );

	for ( int i = 0; i < materialModels.Num(); i++ ) {
		const idMaterialModel *model = materialModels[i];
		if ( args.Argc() > 1 && model->name.Icmp( args.Argv( 1 ) ) ) {
			continue;
		}
		common->Printf( "%s%s\n", model->name.c_str(), !model->isValid ? " (doesn't work)" : model->isLit ? "" : " (without lights)" );
		for ( int j = 0; j < model->fields.Num(); j++ ) {
			const idField &field = model->fields[j];
			if ( field.group.Length() > 0 && ( j == 0 || field.group != model->fields[j - 1].group ) ) {
				common->Printf( "  %s\n", field.group.c_str() );
			}
			common->Printf( "   %-24s %-10s %-12s %s\n", field.name.c_str(), model->values[j].type == MMV_IMAGE ? "image" : idField::TypeName( field.type ),
							field.defaultValue.c_str(), field.description.c_str() );
			if ( model->values[j].type == MMV_CHOICE ) {
				idStr choices;
				for ( int k = 0; k < field.options.Num(); k++ ) {
					choices += k > 0 ? ", " : "";
					choices += field.options[k];
				}
				common->Printf( "   %-24s %s\n", "", choices.c_str() );
			}
		}
	}
}
