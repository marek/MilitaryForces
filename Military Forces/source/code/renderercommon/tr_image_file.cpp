/*
===========================================================================
This file is part of Military Forces.

Military Forces is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Military Forces is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Military Forces; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

#include "tr_common.h"

// worker threads cannot read files, they get the data

static thread_local const pictureFile_t *givenFile;


void R_GivePicture( const pictureFile_t *file )
{
	givenFile = file;
}


long R_ReadPicture( const char *name, void **data )
{
	if ( !givenFile )
		return ri.FS_ReadFile( name, data );

	*data = givenFile->data;
	return givenFile->length;
}


void R_FreePicture( void *data )
{
	if ( !givenFile )
		ri.FS_FreeFile( data );
}
