/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/
// cmodel.c -- model loading

#include "cm_local.h"
#include "cm_simd.h"
#include "cm_patch.h"

#ifdef BSPC

#include "../bspc/l_qfiles.h"

void SetPlaneSignbits (cplane_t *out) {
	int	bits, j;

	// for fast box on planeside test
	bits = 0;
	for (j=0 ; j<3 ; j++) {
		if (out->normal[j] < 0) {
			bits |= 1<<j;
		}
	}
	out->signbits = bits;
}
#endif //BSPC

// to allow boxes to be treated as brush models, we allocate
// some extra indexes along with those needed by the map
constexpr int BOX_BRUSHES = Jobs::mostThreads;	// one box for each thread that can run traces
constexpr int BOX_SIDES = 6 * BOX_BRUSHES;
constexpr int BOX_LEAFS = 2;
constexpr int BOX_PLANES = 12 * BOX_BRUSHES;

#define	LL(x) x=LittleLong(x)


clipMap_t	cm;
traceMarks_t	cm_marks[Jobs::mostThreads];


static byte		*cmod_base;

#ifndef BSPC
cvar_t		*cm_noAreas;
cvar_t		*cm_noCurves;
cvar_t		*cm_wideNodeOffset;
cvar_t		*cm_playerCurveClip;
cvar_t		*cm_debugSurface;
#endif

static cmodel_t	box_models[BOX_BRUSHES];





/*
===============================================================================

					MAP LOADING

===============================================================================
*/

/*
=================
CMod_LoadShaders
=================
*/
static void CMod_LoadShaders( lump_t *l ) {
	dshader_t	*in, *out;
	int			i, count;

	in = static_cast<dshader_t *>(reinterpret_cast<void *>(cmod_base + l->fileofs));
	if (l->filelen % sizeof(*in)) {
		Common::error (ERR_DROP, "CMod_LoadShaders: funny lump size");
	}
	count = l->filelen / sizeof(*in);

	if (count < 1) {
		Common::error (ERR_DROP, "Map with no shaders");
	}
	cm.shaders = Hunk::make<dshader_t>( count, h_high );
	cm.numShaders = count;

	Com_Memcpy( cm.shaders, in, count * sizeof( *cm.shaders ) );

	out = cm.shaders;
	for ( i=0 ; i<count ; i++, in++, out++ ) {
		out->contentFlags = LittleLong( out->contentFlags );
		out->surfaceFlags = LittleLong( out->surfaceFlags );
	}
}


/*
=================
CMod_LoadSubmodels
=================
*/
static void CMod_LoadSubmodels( lump_t *l ) {
	dmodel_t	*in;
	cmodel_t	*out;
	int			i, j, count;
	int			*indexes;

	in = static_cast<dmodel_t *>(reinterpret_cast<void *>(cmod_base + l->fileofs));
	if (l->filelen % sizeof(*in))
		Common::error (ERR_DROP, "CMod_LoadSubmodels: funny lump size");
	count = l->filelen / sizeof(*in);

	if (count < 1)
		Common::error (ERR_DROP, "Map with no models");
	cm.cmodels = Hunk::make<cmodel_t>( count, h_high );
	cm.numSubModels = count;

	if ( count > MAX_SUBMODELS ) {
		Common::error( ERR_DROP, "MAX_SUBMODELS exceeded" );
	}

	for ( i=0 ; i<count ; i++, in++)
	{
		out = &cm.cmodels[i];

		for (j=0 ; j<3 ; j++)
		{	// spread the mins / maxs by a pixel
			out->mins[j] = LittleFloat (in->mins[j]) - 1;
			out->maxs[j] = LittleFloat (in->maxs[j]) + 1;
		}

		if ( i == 0 ) {
			continue;	// world model doesn't need other info
		}

		// make a "leaf" just to hold the model's brushes and surfaces
		out->leaf.numLeafBrushes = LittleLong( in->numBrushes );
		indexes = static_cast<int *>(Hunk::alloc( out->leaf.numLeafBrushes * 4, h_high ));
		out->leaf.firstLeafBrush = indexes - cm.leafbrushes;
		for ( j = 0 ; j < out->leaf.numLeafBrushes ; j++ ) {
			indexes[j] = LittleLong( in->firstBrush ) + j;
		}

		out->leaf.numLeafSurfaces = LittleLong( in->numSurfaces );
		indexes = static_cast<int *>(Hunk::alloc( out->leaf.numLeafSurfaces * 4, h_high ));
		out->leaf.firstLeafSurface = indexes - cm.leafsurfaces;
		for ( j = 0 ; j < out->leaf.numLeafSurfaces ; j++ ) {
			indexes[j] = LittleLong( in->firstSurface ) + j;
		}
	}
}


/*
=================
CMod_LoadNodes

=================
*/
static void CMod_LoadNodes( lump_t *l ) {
	dnode_t		*in;
	int			child;
	cNode_t		*out;
	int			i, j, count;
	
	in = static_cast<dnode_t *>(reinterpret_cast<void *>(cmod_base + l->fileofs));
	if (l->filelen % sizeof(*in))
		Common::error (ERR_DROP, "MOD_LoadBmodel: funny lump size");
	count = l->filelen / sizeof(*in);

	if (count < 1)
		Common::error (ERR_DROP, "Map has no nodes");
	cm.nodes = Hunk::make<cNode_t>( count, h_high );
	cm.numNodes = count;

	out = cm.nodes;

	for (i=0 ; i<count ; i++, out++, in++)
	{
		out->plane = cm.planes + LittleLong( in->planeNum );
		for (j=0 ; j<2 ; j++)
		{
			child = LittleLong (in->children[j]);
			out->children[j] = child;
		}
	}

}

/*
=================
CM_BoundBrush

=================
*/
static void CM_BoundBrush( cbrush_t *b ) {
	b->bounds[0][0] = -b->sides[0].plane->dist;
	b->bounds[1][0] = b->sides[1].plane->dist;

	b->bounds[0][1] = -b->sides[2].plane->dist;
	b->bounds[1][1] = b->sides[3].plane->dist;

	b->bounds[0][2] = -b->sides[4].plane->dist;
	b->bounds[1][2] = b->sides[5].plane->dist;
}


/*
=================
CMod_LoadBrushes

=================
*/
static void CMod_LoadBrushes( lump_t *l ) {
	dbrush_t	*in;
	cbrush_t	*out;
	int			i, count;

	in = static_cast<dbrush_t *>(reinterpret_cast<void *>(cmod_base + l->fileofs));
	if (l->filelen % sizeof(*in)) {
		Common::error (ERR_DROP, "MOD_LoadBmodel: funny lump size");
	}
	count = l->filelen / sizeof(*in);

	cm.brushes = Hunk::make<cbrush_t>( ( BOX_BRUSHES + count ), h_high );
	cm.numBrushes = count;

	out = cm.brushes;

	for ( i=0 ; i<count ; i++, out++, in++ ) {
		out->sides = cm.brushsides + LittleLong(in->firstSide);
		out->numsides = LittleLong(in->numSides);

		out->shaderNum = LittleLong( in->shaderNum );
		if ( out->shaderNum < 0 || out->shaderNum >= cm.numShaders ) {
			Common::error( ERR_DROP, "CMod_LoadBrushes: bad shaderNum: %i", out->shaderNum );
		}
		out->contents = cm.shaders[out->shaderNum].contentFlags;

		CM_BoundBrush( out );

		// pack the side planes four to a block, unused slots get a plane nothing can cross
		const int blocks = ( out->numsides + 3 ) / 4;
		out->planeBlocks = blocks ? Hunk::make<float>( blocks * cmPlaneBlockFloats, h_high ) : nullptr;
		for ( int side = 0 ; side < blocks * 4 ; side++ ) {
			float *block = out->planeBlocks + ( side / 4 ) * cmPlaneBlockFloats;
			const int lane = side & 3;
			if ( side < out->numsides ) {
				const cplane_t *plane = out->sides[side].plane;
				block[lane] = plane->normal[0];
				block[4 + lane] = plane->normal[1];
				block[8 + lane] = plane->normal[2];
				block[12 + lane] = plane->dist;
			} else {
				block[lane] = block[4 + lane] = block[8 + lane] = 0.0f;
				block[12 + lane] = 1.0e30f;
			}
		}
	}

}

/*
=================
CMod_LoadLeafs
=================
*/
static void CMod_LoadLeafs (lump_t *l)
{
	int			i;
	cLeaf_t		*out;
	dleaf_t 	*in;
	int			count;
	
	in = static_cast<dleaf_t *>(reinterpret_cast<void *>(cmod_base + l->fileofs));
	if (l->filelen % sizeof(*in))
		Common::error (ERR_DROP, "MOD_LoadBmodel: funny lump size");
	count = l->filelen / sizeof(*in);

	if (count < 1)
		Common::error (ERR_DROP, "Map with no leafs");

	cm.leafs = Hunk::make<cLeaf_t>( ( BOX_LEAFS + count ), h_high );
	cm.numLeafs = count;

	out = cm.leafs;	
	for ( i=0 ; i<count ; i++, in++, out++)
	{
		out->cluster = LittleLong (in->cluster);
		out->area = LittleLong (in->area);
		out->firstLeafBrush = LittleLong (in->firstLeafBrush);
		out->numLeafBrushes = LittleLong (in->numLeafBrushes);
		out->firstLeafSurface = LittleLong (in->firstLeafSurface);
		out->numLeafSurfaces = LittleLong (in->numLeafSurfaces);

		if (out->cluster >= cm.numClusters)
			cm.numClusters = out->cluster + 1;
		if (out->area >= cm.numAreas)
			cm.numAreas = out->area + 1;
	}

	cm.areas = Hunk::make<cArea_t>( cm.numAreas, h_high );
	cm.areaPortals = Hunk::make<int>( cm.numAreas * cm.numAreas, h_high );
}

/*
=================
CMod_LoadPlanes
=================
*/
static void CMod_LoadPlanes (lump_t *l)
{
	int			i, j;
	cplane_t	*out;
	dplane_t 	*in;
	int			count;
	int			bits;
	
	in = static_cast<dplane_t *>(reinterpret_cast<void *>(cmod_base + l->fileofs));
	if (l->filelen % sizeof(*in))
		Common::error (ERR_DROP, "MOD_LoadBmodel: funny lump size");
	count = l->filelen / sizeof(*in);

	if (count < 1)
		Common::error (ERR_DROP, "Map with no planes");
	cm.planes = Hunk::make<cplane_t>( ( BOX_PLANES + count ), h_high );
	cm.numPlanes = count;

	out = cm.planes;	

	for ( i=0 ; i<count ; i++, in++, out++)
	{
		bits = 0;
		for (j=0 ; j<3 ; j++)
		{
			out->normal[j] = LittleFloat (in->normal[j]);
			if (out->normal[j] < 0)
				bits |= 1<<j;
		}

		out->dist = LittleFloat (in->dist);
		out->type = PlaneTypeForNormal( out->normal );
		out->signbits = bits;
	}
}

/*
=================
CMod_LoadLeafBrushes
=================
*/
static void CMod_LoadLeafBrushes (lump_t *l)
{
	int			i;
	int			*out;
	int		 	*in;
	int			count;
	
	in = static_cast<int *>(reinterpret_cast<void *>(cmod_base + l->fileofs));
	if (l->filelen % sizeof(*in))
		Common::error (ERR_DROP, "MOD_LoadBmodel: funny lump size");
	count = l->filelen / sizeof(*in);

	cm.leafbrushes = Hunk::make<int>( (count + BOX_BRUSHES), h_high );
	cm.numLeafBrushes = count;

	out = cm.leafbrushes;

	for ( i=0 ; i<count ; i++, in++, out++) {
		*out = LittleLong (*in);
	}
}

static void CMod_PackLeaf( cLeaf_t *leaf )
{
	// bounds that are slightly too large are fine, the exact test comes later
	constexpr float brushGrown = SURFACE_CLIP_EPSILON, patchGrown = 2 * SURFACE_CLIP_EPSILON;

	leaf->numPatches = 0;
	for ( int i = 0 ; i < leaf->numLeafSurfaces ; i++ ) {
		if ( cm.surfaces[cm.leafsurfaces[leaf->firstLeafSurface + i]] ) {
			leaf->numPatches++;
		}
	}

	cLeafItem_t *items = Hunk::make<cLeafItem_t>( leaf->numLeafBrushes + leaf->numPatches + 1, h_high );
	leaf->items = items;
	for ( int i = 0 ; i < leaf->numLeafBrushes ; i++ ) {
		const int number = cm.leafbrushes[leaf->firstLeafBrush + i];
		const cbrush_t &brush = cm.brushes[number];
		*items++ = CM_LeafItem( number, brush.contents, brush.bounds[0], brush.bounds[1], brushGrown );
	}
	for ( int i = 0 ; i < leaf->numLeafSurfaces ; i++ ) {
		const int number = cm.leafsurfaces[leaf->firstLeafSurface + i];
		if ( const cPatch_t *patch = cm.surfaces[number] ) {
			*items++ = CM_LeafItem( number, patch->contents, patch->pc->bounds[0], patch->pc->bounds[1], patchGrown );
		}
	}
}

/*
=================
CMod_LoadLeafSurfaces
=================
*/
static void CMod_LoadLeafSurfaces( lump_t *l )
{
	int			i;
	int			*out;
	int		 	*in;
	int			count;
	
	in = static_cast<int *>(reinterpret_cast<void *>(cmod_base + l->fileofs));
	if (l->filelen % sizeof(*in))
		Common::error (ERR_DROP, "MOD_LoadBmodel: funny lump size");
	count = l->filelen / sizeof(*in);

	cm.leafsurfaces = Hunk::make<int>( count, h_high );
	cm.numLeafSurfaces = count;

	out = cm.leafsurfaces;

	for ( i=0 ; i<count ; i++, in++, out++) {
		*out = LittleLong (*in);
	}
}

/*
=================
CMod_LoadBrushSides
=================
*/
static void CMod_LoadBrushSides (lump_t *l)
{
	int				i;
	cbrushside_t	*out;
	dbrushside_t 	*in;
	int				count;
	int				num;

	in = static_cast<dbrushside_t *>(reinterpret_cast<void *>(cmod_base + l->fileofs));
	if ( l->filelen % sizeof(*in) ) {
		Common::error (ERR_DROP, "MOD_LoadBmodel: funny lump size");
	}
	count = l->filelen / sizeof(*in);

	cm.brushsides = Hunk::make<cbrushside_t>( ( BOX_SIDES + count ), h_high );
	cm.numBrushSides = count;

	out = cm.brushsides;	

	for ( i=0 ; i<count ; i++, in++, out++) {
		num = LittleLong( in->planeNum );
		out->plane = &cm.planes[num];
		out->shaderNum = LittleLong( in->shaderNum );
		if ( out->shaderNum < 0 || out->shaderNum >= cm.numShaders ) {
			Common::error( ERR_DROP, "CMod_LoadBrushSides: bad shaderNum: %i", out->shaderNum );
		}
		out->surfaceFlags = cm.shaders[out->shaderNum].surfaceFlags;
	}
}


/*
=================
CMod_LoadEntityString
=================
*/
static void CMod_LoadEntityString( lump_t *l ) {
	cm.entityString = static_cast<char *>(Hunk::alloc( l->filelen, h_high ));
	cm.numEntityChars = l->filelen;
	Com_Memcpy (cm.entityString, cmod_base + l->fileofs, l->filelen);
}

/*
=================
CMod_LoadVisibility
=================
*/
constexpr int VIS_HEADER = 8;
static void CMod_LoadVisibility( lump_t *l ) {
	int		len;
	byte	*buf;

    len = l->filelen;
	if ( !len ) {
		cm.clusterBytes = ( cm.numClusters + 31 ) & ~31;
		cm.visibility = static_cast<byte *>(Hunk::alloc( cm.clusterBytes, h_high ));
		Com_Memset( cm.visibility, 255, cm.clusterBytes );
		return;
	}
	buf = cmod_base + l->fileofs;

	cm.vised = true;
	cm.visibility = static_cast<byte *>(Hunk::alloc( len, h_high ));
	cm.numClusters = LittleLong( (reinterpret_cast<int *>(buf))[0] );
	cm.clusterBytes = LittleLong( (reinterpret_cast<int *>(buf))[1] );
	Com_Memcpy (cm.visibility, buf + VIS_HEADER, len - VIS_HEADER );
}

//==================================================================


/*
=================
CMod_LoadPatches
=================
*/
#define	MAX_PATCH_VERTS		1024
static void CMod_LoadPatches( lump_t *surfs, lump_t *verts ) {
	drawVert_t	*dv, *dv_p;
	dsurface_t	*in;
	int			count;
	int			i, j;
	int			c;
	cPatch_t	*patch;
	vec3_t		points[MAX_PATCH_VERTS];
	int			width, height;
	int			shaderNum;

	in = static_cast<dsurface_t *>(reinterpret_cast<void *>(cmod_base + surfs->fileofs));
	if (surfs->filelen % sizeof(*in))
		Common::error (ERR_DROP, "MOD_LoadBmodel: funny lump size");
	cm.numSurfaces = count = surfs->filelen / sizeof(*in);
	cm.surfaces = Hunk::make<cPatch_t *>( cm.numSurfaces, h_high );

	dv = static_cast<drawVert_t *>(reinterpret_cast<void *>(cmod_base + verts->fileofs));
	if (verts->filelen % sizeof(*dv))
		Common::error (ERR_DROP, "MOD_LoadBmodel: funny lump size");

	// scan through all the surfaces, but only load patches,
	// not planar faces
	for ( i = 0 ; i < count ; i++, in++ ) {
		if ( LittleLong( in->surfaceType ) != MST_PATCH ) {
			continue;		// ignore other surfaces
		}
		// FIXME: check for non-colliding patches

		cm.surfaces[ i ] = patch = Hunk::make<cPatch_t>( 1, h_high );

		// load the full drawverts onto the stack
		width = LittleLong( in->patchWidth );
		height = LittleLong( in->patchHeight );
		c = width * height;
		if ( c > MAX_PATCH_VERTS ) {
			Common::error( ERR_DROP, "ParseMesh: MAX_PATCH_VERTS" );
		}

		dv_p = dv + LittleLong( in->firstVert );
		for ( j = 0 ; j < c ; j++, dv_p++ ) {
			points[j][0] = LittleFloat( dv_p->xyz[0] );
			points[j][1] = LittleFloat( dv_p->xyz[1] );
			points[j][2] = LittleFloat( dv_p->xyz[2] );
		}

		shaderNum = LittleLong( in->shaderNum );
		patch->contents = cm.shaders[shaderNum].contentFlags;
		patch->surfaceFlags = cm.shaders[shaderNum].surfaceFlags;

		// create the internal facet structure
		patch->pc = CollisionWork::generatePatchCollide( width, height, points );
	}
}

//==================================================================

static unsigned CM_LumpChecksum(lump_t *lump) {
	return LittleLong (Com_BlockChecksum (cmod_base + lump->fileofs, lump->filelen));
}

static unsigned CM_Checksum(dheader_t *header) {
	unsigned checksums[16];
	checksums[0] = CM_LumpChecksum(&header->lumps[LUMP_SHADERS]);
	checksums[1] = CM_LumpChecksum(&header->lumps[LUMP_LEAFS]);
	checksums[2] = CM_LumpChecksum(&header->lumps[LUMP_LEAFBRUSHES]);
	checksums[3] = CM_LumpChecksum(&header->lumps[LUMP_LEAFSURFACES]);
	checksums[4] = CM_LumpChecksum(&header->lumps[LUMP_PLANES]);
	checksums[5] = CM_LumpChecksum(&header->lumps[LUMP_BRUSHSIDES]);
	checksums[6] = CM_LumpChecksum(&header->lumps[LUMP_BRUSHES]);
	checksums[7] = CM_LumpChecksum(&header->lumps[LUMP_MODELS]);
	checksums[8] = CM_LumpChecksum(&header->lumps[LUMP_NODES]);
	checksums[9] = CM_LumpChecksum(&header->lumps[LUMP_SURFACES]);
	checksums[10] = CM_LumpChecksum(&header->lumps[LUMP_DRAWVERTS]);

	return LittleLong(Com_BlockChecksum(checksums, 11 * 4));
}

/*
==================
CollisionModel::loadMap

Loads in the map and all submodels
==================
*/
void CollisionModel::loadMap( const char *name, bool clientload, int *checksum ) {
	union {
		int				*i;
		void			*v;
	} buf;
	int				i;
	dheader_t		header;
	int				length;
	static unsigned	last_checksum;

	if ( !name || !name[0] ) {
		Common::error( ERR_DROP, "CollisionModel::loadMap: NULL name" );
	}

#ifndef BSPC
	cm_noAreas = CvarSystem::get ("cm_noAreas", "0", CVAR_CHEAT);
	cm_noCurves = CvarSystem::get ("cm_noCurves", "0", CVAR_CHEAT);
	cm_wideNodeOffset = CvarSystem::get ("cm_wideNodeOffset", "0", CVAR_CHEAT);
	cm_playerCurveClip = CvarSystem::get ("cm_playerCurveClip", "1", CVAR_ARCHIVE|CVAR_CHEAT );
	cm_debugSurface = CvarSystem::get ("r_debugSurfaceUpdate", "1", 0);
#endif
	Common::dPrintf( "CollisionModel::loadMap( %s, %i )\n", name, clientload );

	if ( !strcmp( cm.name, name ) && clientload ) {
		*checksum = last_checksum;
		return;
	}

	// free old stuff
	Com_Memset( &cm, 0, sizeof( cm ) );
	CollisionWork::clearLevelPatches();

	if ( !name[0] ) {
		cm.numLeafs = 1;
		cm.numClusters = 1;
		cm.numAreas = 1;
		cm.cmodels = Hunk::make<cmodel_t>( 1, h_high );
		*checksum = 0;
		return;
	}

	//
	// load the file
	//
#ifndef BSPC
	length = FileSystem::readFile( name, &buf.v );
#else
	length = LoadQuakeFile((quakefile_t *) name, &buf.v);
#endif

	if ( !buf.i ) {
		Common::error (ERR_DROP, "Couldn't load %s", name);
	}

	last_checksum = LittleLong (Com_BlockChecksum (buf.i, length));
	*checksum = last_checksum;

	header = *reinterpret_cast<dheader_t *>(buf.i);
	for (i=0 ; i<sizeof(dheader_t)/4 ; i++) {
		(reinterpret_cast<int *>(&header))[i] = LittleLong ( (reinterpret_cast<int *>(&header))[i]);
	}

	if ( header.version != BSP_VERSION ) {
		Common::error (ERR_DROP, "CollisionModel::loadMap: %s has wrong version number (%i should be %i)"
		, name, header.version, BSP_VERSION );
	}

	cmod_base = reinterpret_cast<byte *>(buf.i);

	// load into heap
	CMod_LoadShaders( &header.lumps[LUMP_SHADERS] );
	CMod_LoadLeafs (&header.lumps[LUMP_LEAFS]);
	CMod_LoadLeafBrushes (&header.lumps[LUMP_LEAFBRUSHES]);
	CMod_LoadLeafSurfaces (&header.lumps[LUMP_LEAFSURFACES]);
	CMod_LoadPlanes (&header.lumps[LUMP_PLANES]);
	CMod_LoadBrushSides (&header.lumps[LUMP_BRUSHSIDES]);
	CMod_LoadBrushes (&header.lumps[LUMP_BRUSHES]);
	CMod_LoadSubmodels (&header.lumps[LUMP_MODELS]);
	CMod_LoadNodes (&header.lumps[LUMP_NODES]);
	CMod_LoadEntityString (&header.lumps[LUMP_ENTITIES]);
	CMod_LoadVisibility( &header.lumps[LUMP_VISIBILITY] );
	CMod_LoadPatches( &header.lumps[LUMP_SURFACES], &header.lumps[LUMP_DRAWVERTS] );

	for ( i = 0 ; i < cm.numLeafs ; i++ ) {
		CMod_PackLeaf( &cm.leafs[i] );
	}
	for ( i = 1 ; i < cm.numSubModels ; i++ ) {
		CMod_PackLeaf( &cm.cmodels[i].leaf );
	}

	// we are NOT freeing the file, because it is cached for the ref
	FileSystem::freeFile (buf.v);

	CollisionWork::initBoxHull ();

	CollisionWork::floodAreaConnections ();

	// allow this to be cached if it is loaded by the server
	if ( !clientload ) {
		Q_strncpyz( cm.name, name, sizeof( cm.name ) );
	}
}

/*
==================
CollisionModel::clearMap
==================
*/
void CollisionModel::clearMap( ) {
	Com_Memset( &cm, 0, sizeof( cm ) );
	CollisionWork::clearLevelPatches();
}

/*
==================
CollisionWork::clipHandleToModel
==================
*/
cmodel_t	*CollisionWork::clipHandleToModel( clipHandle_t handle ) {
	if ( handle < 0 ) {
		Common::error( ERR_DROP, "CollisionWork::clipHandleToModel: bad handle %i", handle );
	}
	if ( handle < cm.numSubModels ) {
		return &cm.cmodels[handle];
	}
	if ( handle == BOX_MODEL_HANDLE ) {
		return &box_models[Jobs::thread()];
	}
	if ( handle < MAX_SUBMODELS ) {
		Common::error( ERR_DROP, "CollisionWork::clipHandleToModel: bad handle %i < %i < %i", 
			cm.numSubModels, handle, MAX_SUBMODELS );
	}
	Common::error( ERR_DROP, "CollisionWork::clipHandleToModel: bad handle %i", handle + MAX_SUBMODELS );

	return nullptr;

}

/*
==================
CollisionModel::inlineModel
==================
*/
clipHandle_t	CollisionModel::inlineModel( int index ) {
	if ( index < 0 || index >= cm.numSubModels ) {
		Common::error (ERR_DROP, "CollisionModel::inlineModel: bad number");
	}
	return index;
}

int		CollisionModel::numClusters( ) {
	return cm.numClusters;
}

int		CollisionModel::numInlineModels( ) {
	return cm.numSubModels;
}

char	*CollisionModel::entityString( ) {
	return cm.entityString;
}

int		CollisionModel::leafCluster( int leafnum ) {
	if (leafnum < 0 || leafnum >= cm.numLeafs) {
		Common::error (ERR_DROP, "CollisionModel::leafCluster: bad number");
	}
	return cm.leafs[leafnum].cluster;
}

int		CollisionModel::leafArea( int leafnum ) {
	if ( leafnum < 0 || leafnum >= cm.numLeafs ) {
		Common::error (ERR_DROP, "CollisionModel::leafArea: bad number");
	}
	return cm.leafs[leafnum].area;
}

//=======================================================================


/*
===================
CollisionWork::initBoxHull

Set up the planes and nodes so that the six floats of a bounding box
can just be stored out and get a proper clipping hull structure.
===================
*/
void CollisionWork::initBoxHull ()
{
	int			i, box;
	int			side;
	cplane_t	*p, *planes;
	cbrushside_t	*s, *sides;
	cbrush_t	*brush;

	for (box=0 ; box<BOX_BRUSHES ; box++)
	{
		planes = &cm.planes[cm.numPlanes + box*12];
		sides = &cm.brushsides[cm.numBrushSides + box*6];

		brush = &cm.brushes[cm.numBrushes + box];
		brush->numsides = 6;
		brush->sides = sides;
		brush->contents = CONTENTS_BODY;

		box_models[box].leaf.numLeafBrushes = 1;
		box_models[box].leaf.firstLeafBrush = cm.numLeafBrushes + box;
		cm.leafbrushes[cm.numLeafBrushes + box] = cm.numBrushes + box;

		for (i=0 ; i<6 ; i++)
		{
			side = i&1;

			// brush sides
			s = &sides[i];
			s->plane = 	planes + (i*2+side);
			s->surfaceFlags = 0;

			// planes
			p = &planes[i*2];
			p->type = i>>1;
			p->signbits = 0;
			VectorClear (p->normal);
			p->normal[i>>1] = 1;

			p = &planes[i*2+1];
			p->type = 3 + (i>>1);
			p->signbits = 0;
			VectorClear (p->normal);
			p->normal[i>>1] = -1;

			SetPlaneSignbits( p );
		}

		cm_marks[box].brushes.assign( cm.numBrushes + BOX_BRUSHES, 0 );
		cm_marks[box].patches.assign( cm.numSurfaces, 0 );
		cm_marks[box].current = 0;
	}
}

void CollisionModel::printCounts( ) {
	int			traces = 0, brushes = 0, patches = 0, points = 0;

	for ( traceMarks_t &marks : cm_marks ) {
		traces += marks.traces;
		brushes += marks.brushTraces;
		patches += marks.patchTraces;
		points += marks.points;
		marks.traces = marks.brushTraces = marks.patchTraces = marks.points = 0;
	}
	Common::printf ("%4i traces  (%ib %ip) %4i points\n", traces, brushes, patches, points);
}

/*
===================
CollisionModel::tempBoxModel

To keep everything totally uniform, bounding boxes are turned into small
BSP trees instead of being compared directly.
Capsules are handled differently though.
===================
*/
clipHandle_t CollisionModel::tempBoxModel( const vec3_t mins, const vec3_t maxs, int capsule ) {
	const int	box = Jobs::thread();
	cplane_t	*box_planes = &cm.planes[cm.numPlanes + box*12];
	cbrush_t	*box_brush = &cm.brushes[cm.numBrushes + box];

	VectorCopy( mins, box_models[box].mins );
	VectorCopy( maxs, box_models[box].maxs );

	if ( capsule ) {
		return CAPSULE_MODEL_HANDLE;
	}

	box_planes[0].dist = maxs[0];
	box_planes[1].dist = -maxs[0];
	box_planes[2].dist = mins[0];
	box_planes[3].dist = -mins[0];
	box_planes[4].dist = maxs[1];
	box_planes[5].dist = -maxs[1];
	box_planes[6].dist = mins[1];
	box_planes[7].dist = -mins[1];
	box_planes[8].dist = maxs[2];
	box_planes[9].dist = -maxs[2];
	box_planes[10].dist = mins[2];
	box_planes[11].dist = -mins[2];

	VectorCopy( mins, box_brush->bounds[0] );
	VectorCopy( maxs, box_brush->bounds[1] );

	return BOX_MODEL_HANDLE;
}

/*
===================
CollisionModel::modelBounds
===================
*/
void CollisionModel::modelBounds( clipHandle_t model, vec3_t mins, vec3_t maxs ) {
	cmodel_t	*cmod;

	cmod = CollisionWork::clipHandleToModel( model );
	VectorCopy( cmod->mins, mins );
	VectorCopy( cmod->maxs, maxs );
}


