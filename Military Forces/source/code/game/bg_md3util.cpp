/*
 * $Id: bg_md3util.c,v 1.3 2005-11-21 17:28:20 thebjoern Exp $
*/

#include "q_shared.h"
#include "../qcommon/qfiles.h"
#include "bg_public.h"
#include <algorithm>
#include <limits>







/*
=================
VehicleData::findTag

providing the file and tagname this functions returns the taginfo
=================
*/


std::optional<md3Tag_t> VehicleData::findTag(const char* fileName, const char* tagname)
{
	const OpenFile file( fileName, FS_READ );
	if( !file ) {
		Common::printf( "Unable to read tag from %s\n", fileName );
		return std::nullopt;
	}
	const fileHandle_t f = file.handle();
	md3Header_t head;
	md3Frame_t	frame;
	FileSystem::read(&head, sizeof(head), f);
	for( int i = 0; i < head.numFrames; ++i ) {
		FileSystem::read(&frame, sizeof(frame), f);
	}
	for( int i = 0; i < head.numTags; ++i ) {
		md3Tag_t tag;
		FileSystem::read(&tag, sizeof(tag), f);
		if( strcmp( tag.name, tagname ) == 0 ) {
			return tag;
		}
	}
	return std::nullopt;
}

/*
=================
VehicleData::getTagsContaining

providing the file this functions returns the tags containing str in their name
num is the number of tags provided in tags
=================
*/

int VehicleData::getTagsContaining(const char* fileName, const char* str, md3Tag_t* tags, int num)
{
	fileHandle_t	f;
	int				i, number = 0, total, len;

	if( !num || !tags ) return 0;
	if( !str) return 0;
	len = strlen(str);
	if( !len ) return 0;

	if( const OpenFile file( fileName, FS_READ ); file ) {
		f = file.handle();
		md3Header_t head;
		md3Frame_t	frame;
		md3Tag_t	tag;
		FileSystem::read(&head, sizeof(head), f);
		for( i = 0; i < head.numFrames; ++i ) {
			FileSystem::read(&frame, sizeof(frame), f);
		}
		// every tag is looked at; num limits the matches kept, not the tags read
		total = head.numTags;
		for( i = 0; i < total && number < num; ++ i ) {
			FileSystem::read(&tag, sizeof(tag), f);
			if( Q_strncmp( tag.name, str, len ) == 0 ) {
				tags[number] = tag;
				number++;
			}
		}
	} else {
		Common::printf( "Unable to open file %s\n", fileName );
	}
	return number;

}


/*
=================
VehicleData::getNumberOfFrames

the number of frames in a model file, or nothing when the file is not there (quiet: part files are optional)
=================
*/

std::optional<int> VehicleData::getNumberOfFrames(const char* fileName)
{
	const OpenFile file( fileName, FS_READ );
	if( !file )
		return std::nullopt;

	md3Header_t head;
	FileSystem::read(&head, sizeof(head), file.handle());
	return head.numFrames;
}

/*
=================
VehicleData::getDimensions

providing the file and the framenumber this functions returns the dimensions of the model
=================
*/

std::optional<ModelBounds> VehicleData::getDimensions(const char* fileName, int frame)
{
	const OpenFile file( fileName, FS_READ );
	if( !file ) {
		Common::printf( "Unable to open file %s\n", fileName );
		return std::nullopt;
	}
	const fileHandle_t f = file.handle();
	md3Header_t head;
	md3Frame_t frames;

	FileSystem::read(&head, sizeof(head), f);
	if( frame < 0 || frame >= head.numFrames ) {
		return std::nullopt;
	}
	for( int i = 0; i <= frame; ++i ) {
		FileSystem::read(&frames, sizeof(frames), f);
	}
	ModelBounds bounds;
	VectorCopy( frames.bounds[0], bounds.mins );
	VectorCopy( frames.bounds[1], bounds.maxs );
	return bounds;
}

std::optional<GroundContact> VehicleData::getGroundContact(const char* fileName)
{
	// model units above the lowest point
	constexpr float treadDepth = 0.35f;

	const FileData file( fileName );
	if( !file || file.length() < static_cast<long>( sizeof(md3Header_t) ) )
		return std::nullopt;
	const byte* data = file.as<byte>();
	const md3Header_t* head = reinterpret_cast<const md3Header_t*>( data );
	const md3Frame_t* frame = reinterpret_cast<const md3Frame_t*>( data + head->ofsFrames );

	float lowest = frame->bounds[1][2];
	GroundContact contact;
	for( const bool measuring : { true, false } )
	{
		const byte* at = data + head->ofsSurfaces;
		for( int s = 0; s < head->numSurfaces; s++ )
		{
			const md3Surface_t* surface = reinterpret_cast<const md3Surface_t*>( at );
			const md3XyzNormal_t* verts = reinterpret_cast<const md3XyzNormal_t*>( at + surface->ofsXyzNormals );
			const md3Triangle_t* triangles = reinterpret_cast<const md3Triangle_t*>( at + surface->ofsTriangles );
			at += surface->ofsEnd;
			for( int t = 0; t < surface->numTriangles; t++ )
			{
				const md3XyzNormal_t* corner[3];
				float top = -std::numeric_limits<float>::max();
				for( int k = 0; k < 3; k++ )
				{
					corner[k] = &verts[triangles[t].indexes[k]];
					const float up = corner[k]->xyz[2] * MD3_XYZ_SCALE;
					top = std::max( top, up );
					if( measuring )
						lowest = std::min( lowest, up );
				}
				if( measuring || top > lowest + treadDepth )
					continue;
				for( const md3XyzNormal_t* v : corner )
				{
					const float ahead = v->xyz[0] * MD3_XYZ_SCALE, left = v->xyz[1] * MD3_XYZ_SCALE;
					contact.back = std::min( contact.back, ahead );
					contact.front = std::max( contact.front, ahead );
					GroundContact::Side& side = left >= 0 ? contact.left : contact.right;
					side.from = std::min( side.from, left );
					side.to = std::max( side.to, left );
				}
			}
		}
	}
	contact.lowest = lowest;
	return contact;
}
