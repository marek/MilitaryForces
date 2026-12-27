#ifndef __CM_LOCAL_H__
#define __CM_LOCAL_H__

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

#include "../game/q_shared.h"
#include "qcommon.h"
#include "cm_polylib.h"
#include "jobs.h"
#include <vector>

inline constexpr int MAX_SUBMODELS = 256;
inline constexpr int BOX_MODEL_HANDLE = 255;
inline constexpr int CAPSULE_MODEL_HANDLE = 254;


struct cNode_t {
	cplane_t	*plane;
	int			children[2];		// negative numbers are leafs
};

// bounds are slightly larger than the brush or patch
struct alignas(16) cLeafItem_t {
	vec3_t		mins;
	int			contents;
	vec3_t		maxs;
	int			number;				// index of the brush or patch
};

struct cLeaf_t {
	int			cluster;
	int			area;

	int			firstLeafBrush;
	int			numLeafBrushes;

	int			firstLeafSurface;
	int			numLeafSurfaces;

	const cLeafItem_t	*items;		// brushes first, then patches, nullptr for the box of an entity
	int			numPatches;
};

struct cmodel_s {
	vec3_t		mins, maxs;
	cLeaf_t		leaf;			// submodels don't reference the main tree
};
using cmodel_t = cmodel_s;

struct cbrushside_t {
	cplane_t	*plane;
	int			surfaceFlags;
	int			shaderNum;
};

struct cbrush_t {
	int			shaderNum;		// the shader that determined the contents
	int			contents;
	vec3_t		bounds[2];
	int			numsides;
	cbrushside_t	*sides;
	float		*planeBlocks;	// side planes packed four to a block for the SIMD trace, null when not packed
};


struct cPatch_t {
	int			surfaceFlags;
	int			contents;
	struct patchCollide_s	*pc;
};


struct cArea_t {
	int			floodnum;
	int			floodvalid;
};

struct clipMap_t {
	char		name[MAX_QPATH];

	int			numShaders;
	dshader_t	*shaders;

	int			numBrushSides;
	cbrushside_t *brushsides;

	int			numPlanes;
	cplane_t	*planes;

	int			numNodes;
	cNode_t		*nodes;

	int			numLeafs;
	cLeaf_t		*leafs;

	int			numLeafBrushes;
	int			*leafbrushes;

	int			numLeafSurfaces;
	int			*leafsurfaces;

	int			numSubModels;
	cmodel_t	*cmodels;

	int			numBrushes;
	cbrush_t	*brushes;

	int			numClusters;
	int			clusterBytes;
	byte		*visibility;
	bool	vised;			// if false, visibility is just a single cluster of ffs

	int			numEntityChars;
	char		*entityString;

	int			numAreas;
	cArea_t		*areas;
	int			*areaPortals;	// [ numAreas*numAreas ] reference counts

	int			numSurfaces;
	cPatch_t	**surfaces;			// non-patches will be NULL

	int			floodvalid;
};


// keep 1/8 unit away to keep the position valid before network snapping
// and to avoid various numeric issues
inline constexpr double SURFACE_CLIP_EPSILON = (0.125);

extern	clipMap_t	cm;

inline cLeafItem_t CM_LeafItem( int number, int contents, const vec3_t mins, const vec3_t maxs, float grown )
{
	cLeafItem_t	item;

	for ( int i = 0 ; i < 3 ; i++ ) {
		item.mins[i] = mins[i] - grown;
		item.maxs[i] = maxs[i] + grown;
	}
	item.contents = contents;
	item.number = number;
	return item;
}

// marks the brushes and patches a trace has already tested, one per thread
struct alignas(64) traceMarks_t {
	std::vector<int>	brushes;
	std::vector<int>	patches;
	int			current;		// number of the current trace
	int			traces, brushTraces, patchTraces, points;

	bool	first( std::vector<int> &seen, int number ) {
		const bool fresh = seen[number] != current;
		seen[number] = current;
		return fresh;
	}
};
extern	traceMarks_t	cm_marks[Jobs::mostThreads];
extern	cvar_t		*cm_debugSurface;	// store the last patch that was hit, to draw it
extern	cvar_t		*cm_noAreas;
extern	cvar_t		*cm_noCurves;
extern	cvar_t		*cm_wideNodeOffset;	// 1 = always use an offset of 2048 units at angled split planes, to compare results
extern	cvar_t		*cm_playerCurveClip;

// cm_test.c

// Used for oriented capsule collision detection
struct sphere_t
{
	bool	use;
	float		radius;
	float		halfheight;
	vec3_t		offset;
};

struct traceWork_t {
	traceMarks_t	*marks;		// marks of the thread that runs this trace
	vec3_t		start;
	vec3_t		end;
	vec3_t		size[2];	// size of the box being swept through the model
	vec3_t		offsets[8];	// [signbits][x] = either size[0][x] or size[1][x]
	float		maxOffset;	// longest corner length from origin
	vec3_t		extents;	// greatest of abs(size[0]) and abs(size[1])
	vec3_t		bounds[2];	// enclosing box of start and end surrounding by size
	vec3_t		modelOrigin;// origin of the model tracing through
	int			contents;	// ored contents of the model tracing through
	bool	isPoint;	// optimized case
	trace_t		trace;		// returned from trace call
	sphere_t	sphere;		// sphere for oriendted capsule collision
};

struct leafList_s {
	int		count;
	int		maxcount;
	bool	overflowed;
	int		*list;
	vec3_t	bounds[2];
	int		lastLeaf;		// for overflows where each leaf can't be stored individually
	void	(*storeLeafs)( struct leafList_s *ll, int nodenum );
};
using leafList_t = leafList_s;


// helpers shared by the collision files. Their signatures use types only these files know
class CollisionWork
{
public:
	static int boxBrushes( const vec3_t mins, const vec3_t maxs, cbrush_t **list, int listsize );
	static void storeLeafs( leafList_t *ll, int nodenum );
	static void storeBrushes( leafList_t *ll, int nodenum );
	static void boxLeafnums_r( leafList_t *ll, int nodenum );
	static cmodel_t *clipHandleToModel( clipHandle_t handle );
	static bool boundsIntersect( const vec3_t mins, const vec3_t maxs, const vec3_t mins2, const vec3_t maxs2 );
	static bool boundsIntersectPoint( const vec3_t mins, const vec3_t maxs, const vec3_t point );
	static void initBoxHull();
	static void floodAreaConnections();

	// cm_patch.cpp
	static struct patchCollide_s *generatePatchCollide( int width, int height, vec3_t *points );
	static void traceThroughPatchCollide( traceWork_t *tw, const struct patchCollide_s *pc );
	static bool positionTestInPatchCollide( traceWork_t *tw, const struct patchCollide_s *pc );
	static void clearLevelPatches( );

private:
	static int c_totalPatchBlocks;
};

#endif // __CM_LOCAL_H__
