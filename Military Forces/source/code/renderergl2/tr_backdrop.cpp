// tr_backdrop.cpp -- main menu backdrop, see tr_backdrop.h

#include "tr_local.h"
#include "tr_dsa.h"
#include "../renderercommon/tr_backdrop.h"

#include <chrono>
#include <future>
#include <memory>
#include <vector>

extern const char *fallbackShader_backdrop_picture_vp;
extern const char *fallbackShader_backdrop_picture_fp;
extern const char *fallbackShader_backdrop_stroke_vp;
extern const char *fallbackShader_backdrop_stroke_fp;
extern const char *fallbackShader_backdrop_blur_fp;
extern const char *fallbackShader_backdrop_finish_fp;
extern const char *fallbackShader_backdrop_vehicle_vp;
extern const char *fallbackShader_backdrop_vehicle_fp;
extern const char *fallbackShader_backdrop_fuel_vp;
extern const char *fallbackShader_backdrop_fuel_fp;

namespace
{
	// size limits and samples of the vehicle layer, uses up to about 256 MB
	constexpr int LAYER_LEAST_W = 1920, LAYER_MOST_W = 3840, LAYER_SAMPLES = 4;
	constexpr int CUT_ACROSS = 1920;			// dark shapes are cut out of a painting in this many blocks across its width
	constexpr float PAINTING_ASPECT = 9.0f / 16.0f;
	constexpr int SMALLEST_PICTURE_W = 1920;
	constexpr int ROWS_AT_ONCE = 270;			// picture rows uploaded per frame, so that loading does not cause a stutter
	constexpr float BLUR_REACH = 3.0f;			// the blur is worked out to this multiple of its width
	constexpr float AROUND = 0.025f, AROUND_BLUR = 4;	// width of the soft surroundings, as a fraction of the screen height / in blur samples

	constexpr vec3_t OVERHEAD = { 0.06f, 0.12f, 1.0f };
	constexpr vec3_t TONE = { 1.0f, 0.84f, 0.60f };
	constexpr float SKIN_MEAN = 0.36f;
	constexpr float NO_WATER = -1e9f;

	constexpr int SMOKE_ACROSS = 4, SMOKE_DOWN = 2;		// pictures of smoke across and down in the smoke texture
	constexpr float SMOKE_MARGIN = 1.0f / 256.0f;

	enum strokeMode_t { STROKE_PAINT, STROKE_MASK, STROKE_THROUGH_MASK };
	enum vehicleMode_t { VEHICLE_ITSELF, VEHICLE_SHADOW, VEHICLE_REFLECTION };

	struct freeByRenderer_t { void operator()( byte *b ) const { ri.Free( b ); } };
	using pixels_t = std::unique_ptr<byte, freeByRenderer_t>;

	struct decoded_t
	{
		pixels_t			pixels;
		int					width = 0, height = 0;
		std::vector<byte>	colours;
	};

	struct picture_t
	{
		std::future<decoded_t>	coming;
		decoded_t				decoded;
		int						rowsSent = 0;
		GLuint					texture = 0;
		bool					ready = false, used = false, plain = false;
	};

	struct loadedSurface_t { GLuint skin; int numIndexes; };
	struct loadedModel_t
	{
		GLuint					vertexes = 0, texCoords = 0, indexes = 0;
		std::vector<loadedSurface_t>	surfaces;
	};

	struct target_t { GLuint framebuffer = 0, texture = 0; };

	struct vertex_t { float place[3], first[4], second[4], colour[4]; };

	bool					started, works;
	ShaderProgram			pictureShader, strokeShader, blurShader, finishShader, vehicleShader, fuelShader;
	std::vector<picture_t>	pictures;			// picture number = index + 1
	std::vector<GLuint>		skins;
	std::vector<loadedModel_t>	models;
	std::vector<vertex_t>	vertexes;
	GLuint					vao, stream;
	int						width, height;		// size of the display, in pixels
	int						layerWidth, layerHeight;
	target_t				canvas, nextCanvas, mask, blurred, layer;
	GLuint					layerSamples, layerColour, layerDepth;
	const target_t			*current;			// the target that is being drawn to

	GLint uniform( const ShaderProgram &shader, const char *name ) { return qglGetUniformLocation( shader.program, name ); }
	void set( const ShaderProgram &s, const char *name, float v ) { qglProgramUniform1fEXT( s.program, uniform( s, name ), v ); }
	void set( const ShaderProgram &s, const char *name, float x, float y ) { qglProgramUniform2fEXT( s.program, uniform( s, name ), x, y ); }
	void set3( const ShaderProgram &s, const char *name, const vec3_t v ) { qglProgramUniform3fEXT( s.program, uniform( s, name ), v[0], v[1], v[2] ); }
	void set4( const ShaderProgram &s, const char *name, const vec4_t v ) { qglProgramUniform4fEXT( s.program, uniform( s, name ), v[0], v[1], v[2], v[3] ); }
	void setSampler( const ShaderProgram &s, const char *name, int unit ) { qglProgramUniform1iEXT( s.program, uniform( s, name ), unit ); }

	void compile( ShaderProgram &shader, const char *name, int attribs, const char *vp, const char *fp )
	{
		if( !shader.initGPUShader( name, attribs, true, "", true, vp, fp ) )
			ri.Error( ERR_FATAL, "Could not load the %s shader!", name );
	}

	GLuint newTexture( int format, int w, int h, GLint wrap, GLint smaller, const void *data = nullptr, GLenum from = GL_RGBA )
	{
		GLuint texture;
		qglGenTextures( 1, &texture );
		qglTextureImage2DEXT( texture, GL_TEXTURE_2D, 0, format, w, h, 0, from, GL_UNSIGNED_BYTE, data );
		qglTextureParameteriEXT( texture, GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, wrap );
		qglTextureParameteriEXT( texture, GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, wrap );
		qglTextureParameteriEXT( texture, GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, smaller );
		qglTextureParameteriEXT( texture, GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
		return texture;
	}

	void deleteTexture( GLuint &texture )
	{
		if( !texture )
			return;
		GL_BindNullTextures();
		qglDeleteTextures( 1, &texture );
		texture = 0;
	}

	bool makeTarget( target_t &target, int w, int h )
	{
		target.texture = newTexture( GL_RGBA8, w, h, GL_CLAMP_TO_EDGE, GL_LINEAR );
		qglGenFramebuffers( 1, &target.framebuffer );
		GL_BindFramebuffer( GL_FRAMEBUFFER, target.framebuffer );
		qglNamedFramebufferTexture2DEXT( target.framebuffer, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, target.texture, 0 );
		return qglCheckNamedFramebufferStatusEXT( target.framebuffer, GL_FRAMEBUFFER ) == GL_FRAMEBUFFER_COMPLETE;
	}

	void deleteTarget( target_t &target )
	{
		if( target.framebuffer )
			qglDeleteFramebuffers( 1, &target.framebuffer );
		target.framebuffer = 0;
		deleteTexture( target.texture );
	}

	bool start()
	{
		if( started )
			return works;
		started = true;
		works = false;
		if( !glRefConfig.framebufferObject || !glRefConfig.framebufferBlit || !glRefConfig.framebufferMultisample || qglesMajorVersion )
			return false;

		compile( pictureShader, "backdrop_picture", ATTR_POSITION | ATTR_TEXCOORD, fallbackShader_backdrop_picture_vp, fallbackShader_backdrop_picture_fp );
		compile( strokeShader, "backdrop_stroke", ATTR_POSITION | ATTR_TEXCOORD, fallbackShader_backdrop_stroke_vp, fallbackShader_backdrop_stroke_fp );
		compile( blurShader, "backdrop_blur", ATTR_POSITION | ATTR_TEXCOORD, fallbackShader_backdrop_picture_vp, fallbackShader_backdrop_blur_fp );
		compile( finishShader, "backdrop_finish", ATTR_POSITION | ATTR_TEXCOORD, fallbackShader_backdrop_picture_vp, fallbackShader_backdrop_finish_fp );
		compile( vehicleShader, "backdrop_vehicle", ATTR_POSITION | ATTR_TEXCOORD | ATTR_NORMAL, fallbackShader_backdrop_vehicle_vp, fallbackShader_backdrop_vehicle_fp );
		compile( fuelShader, "backdrop_fuel", ATTR_POSITION | ATTR_TEXCOORD | ATTR_LIGHTCOORD | ATTR_COLOR, fallbackShader_backdrop_fuel_vp, fallbackShader_backdrop_fuel_fp );
		setSampler( finishShader, "u_Grain", 1 );
		setSampler( finishShader, "u_Around", 2 );
		setSampler( fuelShader, "u_Ball", 1 );
		setSampler( fuelShader, "u_Flames", 2 );

		qglGenBuffers( 1, &stream );
		if( glRefConfig.vertexArrayObject )
			qglGenVertexArrays( 1, &vao );

		width = glConfig.vidWidth;
		height = glConfig.vidHeight;
		// the painting covers the whole display, so it can be wider than the display
		layerWidth = std::clamp( std::max( width, static_cast<int>( std::ceil( height / PAINTING_ASPECT ) ) ), LAYER_LEAST_W, LAYER_MOST_W );
		layerHeight = static_cast<int>( std::ceil( layerWidth * PAINTING_ASPECT ) );
		works = makeTarget( canvas, width, height ) && makeTarget( nextCanvas, width, height ) && makeTarget( mask, width, height )
			&& makeTarget( blurred, width, height ) && makeTarget( layer, layerWidth, layerHeight );

		GLint most = 0;
		qglGetIntegerv( GL_MAX_SAMPLES, &most );
		const int samples = std::min<int>( LAYER_SAMPLES, most );
		qglGenFramebuffers( 1, &layerSamples );
		qglGenRenderbuffers( 1, &layerColour );
		qglGenRenderbuffers( 1, &layerDepth );
		qglNamedRenderbufferStorageMultisampleEXT( layerColour, samples, GL_RGBA8, layerWidth, layerHeight );
		qglNamedRenderbufferStorageMultisampleEXT( layerDepth, samples, GL_DEPTH_COMPONENT24, layerWidth, layerHeight );
		GL_BindFramebuffer( GL_FRAMEBUFFER, layerSamples );
		qglNamedFramebufferRenderbufferEXT( layerSamples, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, layerColour );
		qglNamedFramebufferRenderbufferEXT( layerSamples, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, layerDepth );
		works = works && qglCheckNamedFramebufferStatusEXT( layerSamples, GL_FRAMEBUFFER ) == GL_FRAMEBUFFER_COMPLETE;
		return works;
	}

	float easy( float k )
	{
		k = Com_Clamp( 0, 1, k );
		return k * k * ( 3 - 2 * k );
	}

	bool within( const std::vector<float> &outline, float x, float y )
	{
		bool inside = false;
		const size_t n = outline.size() / 2;
		for( size_t i = 0, j = n - 1; i < n; j = i++ )
		{
			const float xi = outline[2 * i], yi = outline[2 * i + 1], xj = outline[2 * j], yj = outline[2 * j + 1];
			if( ( yi > y ) != ( yj > y ) && x < ( xj - xi ) * ( y - yi ) / ( yj - yi ) + xi )
				inside = !inside;
		}
		return inside;
	}

	void average( const decoded_t &from, int x0, int y0, int x1, int y1, float sum[3] )
	{
		sum[0] = sum[1] = sum[2] = 0;
		for( int y = y0; y < y1; y++ )
		{
			const byte *p = from.pixels.get() + 4 * ( y * from.width + x0 );
			for( int x = x0; x < x1; x++, p += 4 )
			{
				sum[0] += p[0];
				sum[1] += p[1];
				sum[2] += p[2];
			}
		}
		const float count = std::max( ( x1 - x0 ) * ( y1 - y0 ), 1 );
		for( int i = 0; i < 3; i++ )
			sum[i] /= count;
	}

	void cut( decoded_t &picture, const std::vector<float> &outline, float solid, float clear )
	{
		const int block = std::max( picture.width / CUT_ACROSS, 1 );
		for( int y = 0; y < picture.height; y += block )
		{
			for( int x = 0; x < picture.width; x += block )
			{
				const int x1 = std::min( x + block, picture.width ), y1 = std::min( y + block, picture.height );
				float alpha = 0;
				if( within( outline, ( x + 0.5f * block ) / picture.width, ( y + 0.5f * block ) / picture.height ) )
				{
					float c[3];
					average( picture, x, y, x1, y1, c );
					alpha = 1 - easy( ( ( 0.30f * c[0] + 0.59f * c[1] + 0.11f * c[2] ) / 255 - solid ) / ( clear - solid ) );
				}
				for( int j = y; j < y1; j++ )
				{
					for( int i = x; i < x1; i++ )
						picture.pixels.get()[4 * ( j * picture.width + i ) + 3] = static_cast<byte>( alpha * 255 + 0.5f );
				}
			}
		}
	}

	decoded_t decode( std::string name, std::vector<byte> file, std::vector<float> outline, float solid, float clear, bool plain )
	{
		decoded_t out;
		byte *pixels = nullptr;
		pictureFile_t given = { file.data(), static_cast<long>( file.size() ) };

		R_GivePicture( &given );
		if( !Q_stricmp( COM_GetExtension( name.c_str() ), "png" ) )
			R_LoadPNG( name.c_str(), &pixels, &out.width, &out.height );
		else
			R_LoadJPG( name.c_str(), &pixels, &out.width, &out.height );
		R_GivePicture( nullptr );
		out.pixels.reset( pixels );
		if( !pixels )
			return out;

		out.colours.resize( BACKDROP_COLOURS_BYTES );
		for( int y = 0; y < BACKDROP_COLOURS_H; y++ )
		{
			for( int x = 0; x < BACKDROP_COLOURS_W; x++ )
			{
				float c[3];
				average( out, x * out.width / BACKDROP_COLOURS_W, y * out.height / BACKDROP_COLOURS_H,
					( x + 1 ) * out.width / BACKDROP_COLOURS_W, ( y + 1 ) * out.height / BACKDROP_COLOURS_H, c );
				for( int i = 0; i < 3; i++ )
					out.colours[3 * ( y * BACKDROP_COLOURS_W + x ) + i] = static_cast<byte>( c[i] + 0.5f );
			}
		}

		if( !outline.empty() )
			cut( out, outline, solid, clear );
		for( size_t i = 0, n = plain ? 0 : static_cast<size_t>( out.width ) * out.height; i < n; i++ )
		{
			byte *p = pixels + 4 * i;
			if( p[3] < 255 )
			{
				for( int k = 0; k < 3; k++ )
					p[k] = static_cast<byte>( ( p[k] * p[3] + 127 ) / 255 );
			}
		}
		return out;
	}

	picture_t *pictureOf( int number )
	{
		return number > 0 && number <= static_cast<int>( pictures.size() ) && pictures[number - 1].used ? &pictures[number - 1] : nullptr;
	}

	int newPicture( const char *file, const backdropCut_t *cutOut, bool plain )
	{
		void *data;
		char found[MAX_QPATH];
		if( !tr.registered || !start() || !R_FindPictureFile( file, found, sizeof( found ) ) )
			return 0;
		const long length = ri.FS_ReadFile( found, &data );
		if( length <= 0 )
			return 0;

		std::vector<byte> bytes( static_cast<byte *>( data ), static_cast<byte *>( data ) + length );
		ri.FS_FreeFile( data );
		std::vector<float> outline;
		if( cutOut )
			outline.assign( &cutOut->outline[0][0], &cutOut->outline[0][0] + 2 * cutOut->numPoints );

		auto place = std::ranges::find_if( pictures, []( const picture_t &p ) { return !p.used; } );
		if( place == pictures.end() )
			place = pictures.emplace( pictures.end() );
		*place = picture_t{};
		place->used = true;
		place->coming = std::async( std::launch::async, decode, std::string( found ), std::move( bytes ), std::move( outline ),
			cutOut ? cutOut->solid : 0.0f, cutOut ? cutOut->clear : 1.0f, plain );
		place->plain = plain;
		return static_cast<int>( place - pictures.begin() ) + 1;
	}

	bool pictureReady( int number, bool wait )
	{
		picture_t *picture = pictureOf( number );
		if( !picture )
			return false;
		if( picture->ready )
			return true;
		if( picture->coming.valid() )
		{
			if( !wait && picture->coming.wait_for( std::chrono::seconds( 0 ) ) != std::future_status::ready )
				return false;
			picture->decoded = picture->coming.get();
		}
		decoded_t &d = picture->decoded;
		if( !d.pixels )
			return false;
		if( !picture->texture )
			picture->texture = newTexture( GL_RGBA8, d.width, d.height, GL_CLAMP_TO_EDGE, picture->plain ? GL_LINEAR : GL_LINEAR_MIPMAP_NEAREST );
		do
		{
			const int rows = std::min( ROWS_AT_ONCE, d.height - picture->rowsSent );
			if( rows > 0 )
				qglTextureSubImage2DEXT( picture->texture, GL_TEXTURE_2D, 0, 0, picture->rowsSent, d.width, rows, GL_RGBA, GL_UNSIGNED_BYTE,
					d.pixels.get() + 4 * static_cast<size_t>( d.width ) * picture->rowsSent );
			picture->rowsSent += rows;
		} while( wait && picture->rowsSent < d.height );
		if( picture->rowsSent < d.height )
			return false;
		if( !picture->plain )
		{
			// the smaller mip levels look too soft, even on small displays
			int smallest = 0;
			while( ( d.width >> ( smallest + 1 ) ) >= SMALLEST_PICTURE_W )
				smallest++;
			qglTextureParameteriEXT( picture->texture, GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, smallest );
			qglGenerateTextureMipmapEXT( picture->texture, GL_TEXTURE_2D );
		}
		d.pixels.reset();
		return picture->ready = true;
	}

	void freePicture( int number )
	{
		if( picture_t *picture = pictureOf( number ) )
		{
			deleteTexture( picture->texture );
			*picture = picture_t{};
		}
	}

	const byte *pictureColours( int number )
	{
		const picture_t *picture = pictureOf( number );
		return picture && picture->ready ? picture->decoded.colours.data() : nullptr;
	}

	GLuint textureOf( int number )
	{
		const picture_t *picture = pictureOf( number );
		return picture ? picture->texture : 0;
	}

	constexpr byte PNG_FIRST_BYTE = 0x89;

	int newSkin( const byte *file, int length )
	{
		if( !tr.registered || !start() )
			return 0;
		byte *pixels = nullptr;
		int w, h;
		pictureFile_t given = { const_cast<byte *>( file ), length };
		R_GivePicture( &given );
		if( length > 0 && file[0] == PNG_FIRST_BYTE )
			R_LoadPNG( "a backdrop skin", &pixels, &w, &h );
		else
			R_LoadJPG( "a backdrop skin", &pixels, &w, &h );
		R_GivePicture( nullptr );
		if( !pixels )
			return 0;
		skins.push_back( newTexture( GL_RGBA8, w, h, GL_REPEAT, GL_LINEAR_MIPMAP_LINEAR, pixels ) );
		qglGenerateTextureMipmapEXT( skins.back(), GL_TEXTURE_2D );
		ri.Free( pixels );
		return static_cast<int>( skins.size() );
	}

	GLuint newBuffer( GLenum target, size_t bytes, const void *data )
	{
		GLuint buffer;
		qglGenBuffers( 1, &buffer );
		qglBindBuffer( target, buffer );
		qglBufferData( target, bytes, data, GL_STATIC_DRAW );
		qglBindBuffer( target, 0 );
		return buffer;
	}

	int newModel( const backdropModel_t *from )
	{
		if( !tr.registered || !start() )
			return 0;
		R_IssuePendingRenderCommands();
		R_BindNullVao();
		if( vao )
			qglBindVertexArray( vao );

		loadedModel_t &model = models.emplace_back();
		model.vertexes = newBuffer( GL_ARRAY_BUFFER, from->numVertexes * 6 * sizeof( float ), from->vertexes );
		if( from->texCoords )
			model.texCoords = newBuffer( GL_ARRAY_BUFFER, from->numVertexes * 2 * sizeof( float ), from->texCoords );
		model.indexes = newBuffer( GL_ELEMENT_ARRAY_BUFFER, from->numIndexes * sizeof( uint16_t ), from->indexes );
		for( int i = 0; i < from->numSurfaces; i++ )
		{
			const int skin = from->surfaces[i].skin;
			model.surfaces.push_back( { skin > 0 && skin <= static_cast<int>( skins.size() ) ? skins[skin - 1] : 0, from->surfaces[i].numIndexes } );
		}
		if( model.surfaces.empty() )
			model.surfaces.push_back( { 0, from->numIndexes } );
		if( vao )
			qglBindVertexArray( 0 );
		return static_cast<int>( models.size() );
	}

	void drawOn( const target_t &target, int w, int h )
	{
		current = &target;
		GL_BindFramebuffer( GL_FRAMEBUFFER, target.framebuffer );
		qglViewport( 0, 0, w, h );
		qglScissor( 0, 0, w, h );
	}

	void blend( bool add )
	{
		GL_State( GLS_DEPTHTEST_DISABLE | GLS_SRCBLEND_ONE | ( add ? GLS_DSTBLEND_ONE : GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA ) );
	}

	void attribute( int index, int size, size_t offset )
	{
		qglEnableVertexAttribArray( index );
		qglVertexAttribPointer( index, size, GL_FLOAT, GL_FALSE, sizeof( vertex_t ), reinterpret_cast<const void *>( offset ) );
	}

	void drawVertexes( const ShaderProgram &shader )
	{
		if( vertexes.empty() )
			return;
		GL_UseProgram( shader.program );
		qglBindBuffer( GL_ARRAY_BUFFER, stream );
		qglBufferData( GL_ARRAY_BUFFER, vertexes.size() * sizeof( vertex_t ), vertexes.data(), GL_DYNAMIC_DRAW );
		attribute( ATTR_INDEX_POSITION, 3, offsetof( vertex_t, place ) );
		attribute( ATTR_INDEX_TEXCOORD, 4, offsetof( vertex_t, first ) );
		attribute( ATTR_INDEX_LIGHTCOORD, 4, offsetof( vertex_t, second ) );
		attribute( ATTR_INDEX_COLOR, 4, offsetof( vertex_t, colour ) );
		qglDisableVertexAttribArray( ATTR_INDEX_NORMAL );
		qglDrawArrays( GL_TRIANGLES, 0, static_cast<GLsizei>( vertexes.size() ) );
		vertexes.clear();
	}

	constexpr int CORNERS[6][2] = { { 0, 0 }, { 1, 0 }, { 1, 1 }, { 0, 0 }, { 1, 1 }, { 0, 1 } };

	void wholeTarget()
	{
		for( const auto &c : CORNERS )
			vertexes.push_back( { { 2.0f * c[0] - 1, 2.0f * c[1] - 1, 0 }, { static_cast<float>( c[0] ), static_cast<float>( c[1] ) } } );
	}

	void drawTexture( GLuint texture, const backdropPictureStep_t &p, bool drawnHere )
	{
		const float cs = std::cos( p.turn ), sn = std::sin( p.turn );
		for( const auto &c : CORNERS )
		{
			const float ax = ( c[0] - 0.5f ) * p.w, ay = ( c[1] - 0.5f ) * p.h;
			const float x = p.x + ax * cs - ay * sn, y = p.y + ax * sn + ay * cs;
			vertexes.push_back( { { 2 * x / width - 1, 1 - 2 * y / height, 0 }, { static_cast<float>( c[0] ), drawnHere ? 1.0f - c[1] : p.from + ( p.to - p.from ) * c[1] } } );
		}
		GL_BindMultiTexture( GL_TEXTURE0, GL_TEXTURE_2D, texture );
		set4( pictureShader, "u_Colour", p.colour );
		set( pictureShader, "u_Shape", p.shape ? 1.0f : 0.0f );
		blend( p.add );
		drawVertexes( pictureShader );
	}

	void drawLayer( const backdropScene_t &scene, const target_t &onto )
	{
		GL_BindFramebuffer( GL_READ_FRAMEBUFFER, layerSamples );
		GL_BindFramebuffer( GL_DRAW_FRAMEBUFFER, layer.framebuffer );
		qglBlitFramebuffer( 0, 0, layerWidth, layerHeight, 0, 0, layerWidth, layerHeight, GL_COLOR_BUFFER_BIT, GL_NEAREST );
		drawOn( onto, width, height );

		backdropPictureStep_t whole = {};
		whole.x = scene.x + 0.5f * scene.w;
		whole.y = scene.y + 0.5f * scene.h;
		whole.w = scene.w;
		whole.h = scene.h;
		Vector4Set( whole.colour, 1, 1, 1, 1 );
		drawTexture( layer.texture, whole, true );
	}

	void clearLayer()
	{
		GL_BindFramebuffer( GL_FRAMEBUFFER, layerSamples );
		qglViewport( 0, 0, layerWidth, layerHeight );
		qglScissor( 0, 0, layerWidth, layerHeight );
		GL_State( GLS_DEFAULT );				// depth clear needs depth writes on
		qglClearColor( 0, 0, 0, 0 );
		qglClear( GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT );
	}

	void drawStroke( const backdropScene_t &scene, const backdropStrokeStep_t &s, const target_t &onto )
	{
		const vec4_t stops = { s.alpha[0], s.alpha[1], s.alpha[2], s.middle }, way = { s.from[0], s.from[1], s.to[0], s.to[1] };
		float low[2] = { 1e9f, 1e9f }, high[2] = { -1e9f, -1e9f };
		std::vector<vertex_t> all;

		for( int stroke = 0; stroke < s.numStrokes; stroke++ )
		{
			const backdropSection_t *section = scene.sections + s.firstSection + stroke * s.sectionsEach;
			float length = 0;
			for( int i = 1; i < s.sectionsEach; i++ )
				length += std::hypot( section[i].middle[0] - section[i - 1].middle[0], section[i].middle[1] - section[i - 1].middle[1] );

			float gone = 0;
			for( int i = 1; i < s.sectionsEach; i++ )
			{
				const backdropSection_t *ends[2] = { &section[i - 1], &section[i] };
				const float dx = ends[1]->middle[0] - ends[0]->middle[0], dy = ends[1]->middle[1] - ends[0]->middle[1], step = std::hypot( dx, dy );
				if( step <= 0 )
					continue;
				for( const auto &c : CORNERS )
				{
					const backdropSection_t &e = *ends[c[0]];
					const float wide = std::hypot( e.half[0], e.half[1] ), side = c[1] ? 1.0f : -1.0f, out = wide + 1;		// one extra pixel for the soft edge
					const float more = s.roundEnds ? wide + 1 : 1;
					const float beyond = c[0] == 0 && i == 1 ? -more : c[0] == 1 && i == s.sectionsEach - 1 ? more : 0;
					const float x = e.middle[0] + side * out * e.half[0] / std::max( wide, 1e-6f ) + beyond * dx / step;
					const float y = e.middle[1] + side * out * e.half[1] / std::max( wide, 1e-6f ) + beyond * dy / step;
					all.push_back( { { x, y, 0 }, { side * out, wide, gone + c[0] * step + beyond, length } } );
					low[0] = std::min( low[0], x );
					low[1] = std::min( low[1], y );
					high[0] = std::max( high[0], x );
					high[1] = std::max( high[1], y );
				}
				gone += step;
			}
		}
		if( all.empty() )
			return;

		set( strokeShader, "u_Size", static_cast<float>( width ), static_cast<float>( height ) );
		set( strokeShader, "u_Round", s.roundEnds ? 1.0f : 0.0f );
		set3( strokeShader, "u_Colour", s.colour );
		set4( strokeShader, "u_Stops", stops );
		set4( strokeShader, "u_Way", way );

		const bool alone = s.numStrokes == 1 && s.sectionsEach == 2;
		if( alone && s.blur <= 0 )
		{
			set( strokeShader, "u_Mode", STROKE_PAINT );
			blend( s.add );
			vertexes.swap( all );
			drawVertexes( strokeShader );
			return;
		}

		const float more = 2 + std::ceil( BLUR_REACH * s.blur );
		const int x0 = Com_Clamp( 0, width, std::floor( low[0] - more ) ), x1 = Com_Clamp( 0, width, std::ceil( high[0] + more ) );
		const int y0 = Com_Clamp( 0, height, std::floor( height - high[1] - more ) ), y1 = Com_Clamp( 0, height, std::ceil( height - low[1] + more ) );
		if( x1 <= x0 || y1 <= y0 )
			return;
		const auto part = [&]( const target_t &target, int around = 0 ) {
			drawOn( target, width, height );
			qglScissor( x0 - around, y0 - around, x1 - x0 + 2 * around, y1 - y0 + 2 * around );
		};

		// the blur also reads pixels outside the area it fills
		const int reach = static_cast<int>( std::ceil( BLUR_REACH * s.blur ) ) + 1;
		qglClearColor( 0, 0, 0, 0 );
		if( s.blur > 0 )
		{
			part( blurred, reach );
			qglClear( GL_COLOR_BUFFER_BIT );
		}
		part( mask, reach );
		qglClear( GL_COLOR_BUFFER_BIT );
		if( alone )
		{
			set( strokeShader, "u_Mode", STROKE_PAINT );
			blend( false );
			vertexes.swap( all );
			drawVertexes( strokeShader );
		}
		else
		{
			set( strokeShader, "u_Mode", STROKE_MASK );
			blend( true );
			qglBlendEquation( GL_MAX );
			vertexes.swap( all );
			drawVertexes( strokeShader );
			qglBlendEquation( GL_FUNC_ADD );
		}

		if( s.blur > 0 )
		{
			set( blurShader, "u_Blur", s.blur );
			GL_State( GLS_DEPTHTEST_DISABLE );
			part( blurred );
			set( blurShader, "u_Step", 1.0f / width, 0 );
			GL_BindMultiTexture( GL_TEXTURE0, GL_TEXTURE_2D, mask.texture );
			wholeTarget();
			drawVertexes( blurShader );
			part( mask );
			set( blurShader, "u_Step", 0, 1.0f / height );
			GL_BindMultiTexture( GL_TEXTURE0, GL_TEXTURE_2D, blurred.texture );
			wholeTarget();
			drawVertexes( blurShader );
		}

		part( onto );
		blend( s.add );
		GL_BindMultiTexture( GL_TEXTURE0, GL_TEXTURE_2D, mask.texture );
		if( alone )
		{
			set4( pictureShader, "u_Colour", colorWhite );
			set( pictureShader, "u_Shape", 0 );
			wholeTarget();
			drawVertexes( pictureShader );
		}
		else
		{
			set( strokeShader, "u_Mode", STROKE_THROUGH_MASK );
			for( const auto &c : CORNERS )
				vertexes.push_back( { { static_cast<float>( c[0] * width ), static_cast<float>( ( 1 - c[1] ) * height ), 0 }, { static_cast<float>( c[0] ), static_cast<float>( c[1] ) } } );
			drawVertexes( strokeShader );
		}
		qglScissor( 0, 0, width, height );
	}

	void drawVehicles( const backdropScene_t &scene, const backdropVehiclesStep_t &v, const target_t &onto )
	{
		clearLayer();
		GL_State( GLS_DEPTHMASK_TRUE | GLS_SRCBLEND_ONE | GLS_DSTBLEND_ONE_MINUS_SRC_ALPHA );
		qglDepthFunc( GL_LESS );		// with GL_LESS overlapping parts of a shadow darken a pixel only once
		GL_UseProgram( vehicleShader.program );
		set3( vehicleShader, "u_Camera", v.camera );
		set3( vehicleShader, "u_Overhead", OVERHEAD );
		set3( vehicleShader, "u_Light", v.light );
		set3( vehicleShader, "u_Tone", TONE );
		set3( vehicleShader, "u_Air", v.haze );
		set4( vehicleShader, "u_Material", v.material );
		set4( vehicleShader, "u_Mud", v.mud );
		set( vehicleShader, "u_Water", v.water ? 0 : NO_WATER );

		const auto pass = [&]( vehicleMode_t mode, float alpha ) {
			set( vehicleShader, "u_Mode", mode );
			set( vehicleShader, "u_Alpha", alpha );
			for( int i = v.first; i < v.first + v.count; i++ )
			{
				const backdropVehicle_t &one = scene.vehicles[i];
				if( one.model < 1 || one.model > static_cast<int>( models.size() ) )
					continue;
				const loadedModel_t &model = models[one.model - 1];
				qglProgramUniformMatrix4fvEXT( vehicleShader.program, uniform( vehicleShader, "u_Place" ), 1, GL_FALSE, one.place );
				set( vehicleShader, "u_Ground", one.ground );
				qglDisableVertexAttribArray( ATTR_INDEX_LIGHTCOORD );
				qglDisableVertexAttribArray( ATTR_INDEX_COLOR );
				qglDisableVertexAttribArray( ATTR_INDEX_TEXCOORD );
				qglBindBuffer( GL_ARRAY_BUFFER, model.vertexes );
				qglEnableVertexAttribArray( ATTR_INDEX_POSITION );
				qglEnableVertexAttribArray( ATTR_INDEX_NORMAL );
				qglVertexAttribPointer( ATTR_INDEX_POSITION, 3, GL_FLOAT, GL_FALSE, 6 * sizeof( float ), nullptr );
				qglVertexAttribPointer( ATTR_INDEX_NORMAL, 3, GL_FLOAT, GL_FALSE, 6 * sizeof( float ), reinterpret_cast<const void *>( 3 * sizeof( float ) ) );
				if( model.texCoords )
				{
					qglBindBuffer( GL_ARRAY_BUFFER, model.texCoords );
					qglEnableVertexAttribArray( ATTR_INDEX_TEXCOORD );
					qglVertexAttribPointer( ATTR_INDEX_TEXCOORD, 2, GL_FLOAT, GL_FALSE, 0, nullptr );
				}
				qglBindBuffer( GL_ELEMENT_ARRAY_BUFFER, model.indexes );
				size_t from = 0;
				for( const loadedSurface_t &surface : model.surfaces )
				{
					set( vehicleShader, "u_SkinMean", surface.skin ? SKIN_MEAN : 0 );
					if( surface.skin )
						GL_BindMultiTexture( GL_TEXTURE0, GL_TEXTURE_2D, surface.skin );
					qglDrawElements( GL_TRIANGLES, surface.numIndexes, GL_UNSIGNED_SHORT, reinterpret_cast<const void *>( from * sizeof( uint16_t ) ) );
					from += surface.numIndexes;
				}
			}
			qglClear( GL_DEPTH_BUFFER_BIT );
		};
		if( v.shadow > 0 )
			pass( VEHICLE_SHADOW, v.shadow );
		if( v.reflect > 0 )
			pass( VEHICLE_REFLECTION, v.reflect );
		pass( VEHICLE_ITSELF, 1 );
		qglBindBuffer( GL_ELEMENT_ARRAY_BUFFER, 0 );
		qglDepthFunc( GL_LEQUAL );
		drawLayer( scene, onto );
	}

	void drawFuel( const backdropScene_t &scene, const backdropFuelStep_t &f, const target_t &onto )
	{
		clearLayer();
		for( int i = f.first; i < f.first + f.count; i++ )
		{
			const backdropPiece_t &q = scene.pieces[i];
			const float cs = std::cos( q.turn ), sn = std::sin( q.turn );
			for( const auto &c : CORNERS )
			{
				const float ax = ( 2 * c[0] - 1 ) * q.w, ay = ( 2 * c[1] - 1 ) * q.h;
				const float x = q.x + ax * cs - ay * sn, y = q.y + ( ax * sn + ay * cs ) / PAINTING_ASPECT;
				float s = q.mirrored ? 1 - c[0] : c[0], t = c[1];
				if( q.as == backdropFuel_t::SMOKE )
				{
					s = ( q.still % SMOKE_ACROSS + SMOKE_MARGIN + ( 1 - 2 * SMOKE_MARGIN ) * s ) / SMOKE_ACROSS;
					t = ( q.still / SMOKE_ACROSS + SMOKE_MARGIN + ( 1 - 2 * SMOKE_MARGIN ) * t ) / SMOKE_DOWN;
				}
				vertexes.push_back( { { 2 * x - 1, 1 - 2 * y, 0 }, { s, t, q.moment, q.frameBlend }, { static_cast<float>( q.as ), q.burnt, q.kind, 0 },
					{ q.colour[0], q.colour[1], q.colour[2], q.colour[3] } } );
			}
		}
		GL_BindMultiTexture( GL_TEXTURE0, GL_TEXTURE_2D, textureOf( f.smoke ) );
		GL_BindMultiTexture( GL_TEXTURE1, GL_TEXTURE_2D, textureOf( f.ball ) );
		GL_BindMultiTexture( GL_TEXTURE2, GL_TEXTURE_2D, textureOf( f.flames ) );
		set4( fuelShader, "u_Air", f.haze );
		set4( fuelShader, "u_Tone", f.tone );
		set( fuelShader, "u_Dim", f.dim );
		blend( false );
		drawVertexes( fuelShader );
		drawLayer( scene, onto );
	}

	void drawScene( const backdropScene_t &scene, const target_t &onto )
	{
		drawOn( onto, width, height );
		qglClearColor( 0, 0, 0, 1 );
		qglClear( GL_COLOR_BUFFER_BIT );
		for( int i = 0; i < scene.numSteps; i++ )
		{
			const backdropStep_t &step = scene.steps[i];
			switch( step.kind )
			{
			case backdropStepKind_t::PICTURE:
				if( const GLuint texture = textureOf( step.picture.picture ) )
					drawTexture( texture, step.picture, false );
				break;
			case backdropStepKind_t::STROKE:
				drawStroke( scene, step.stroke, onto );
				break;
			case backdropStepKind_t::VEHICLES:
				drawVehicles( scene, step.vehicles, onto );
				break;
			case backdropStepKind_t::FUEL:
				drawFuel( scene, step.fuel, onto );
				break;
			case backdropStepKind_t::FILL:
			{
				backdropPictureStep_t whole = {};
				whole.x = 0.5f * width;
				whole.y = 0.5f * height;
				whole.w = width;
				whole.h = height;
				whole.to = 1;
				whole.shape = whole.add = true;
				Vector4Copy( step.fill, whole.colour );
				drawTexture( tr.whiteImage->texnum, whole, false );
				break;
			}
			}
		}
	}

	void measureAround( float end )
	{
		const float apart = AROUND * height / AROUND_BLUR;
		const auto pass = [&]( const target_t &from, const target_t &onto, float x, float y ) {
			drawOn( onto, width, height );
			qglScissor( 0, 0, std::min( width, static_cast<int>( std::ceil( end ) ) + 1 ), height );
			set( blurShader, "u_Blur", AROUND_BLUR );
			set( blurShader, "u_Step", x, y );
			GL_BindMultiTexture( GL_TEXTURE0, GL_TEXTURE_2D, from.texture );
			wholeTarget();
			drawVertexes( blurShader );
		};
		GL_State( GLS_DEPTHTEST_DISABLE );
		pass( canvas, blurred, apart / width, 0 );
		pass( blurred, mask, 0, apart / height );
		qglScissor( 0, 0, width, height );
	}

	bool drawFrame( const backdropFrame_t *frame )
	{
		if( !tr.registered || !start() )
			return false;
		R_IssuePendingRenderCommands();
		R_BindNullVao();
		if( vao )
			qglBindVertexArray( vao );
		GL_Cull( CT_TWO_SIDED );

		drawScene( frame->scene, canvas );
		if( frame->nextShows > 0 )
		{
			drawScene( frame->next, nextCanvas );
			drawOn( canvas, width, height );
			backdropPictureStep_t whole = {};
			whole.x = 0.5f * width;
			whole.y = 0.5f * height;
			whole.w = width;
			whole.h = height;
			Vector4Set( whole.colour, 1, 1, 1, frame->nextShows );
			drawTexture( nextCanvas.texture, whole, true );
		}

		if( frame->wordsEnd > 0 )
			measureAround( frame->wordsEnd );

		glState.currentFBO = nullptr;
		GL_BindFramebuffer( GL_FRAMEBUFFER, 0 );
		FBO_Bind( tr.renderFbo );
		qglViewport( 0, 0, width, height );
		qglScissor( 0, 0, width, height );
		GL_State( GLS_DEPTHTEST_DISABLE );
		const picture_t *grain = pictureOf( frame->grain );
		if( grain && grain->ready )
		{
			// picture rows go from top to bottom, display rows from bottom to top
			const float w = grain->decoded.width, h = grain->decoded.height;
			const vec4_t place = { frame->grainX / w, ( height + frame->grainY ) / h, 1 / w, -1 / h };
			qglTextureParameteriEXT( grain->texture, GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT );
			qglTextureParameteriEXT( grain->texture, GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT );
			GL_BindMultiTexture( GL_TEXTURE1, GL_TEXTURE_2D, grain->texture );
			set4( finishShader, "u_GrainPlace", place );
		}
		set( finishShader, "u_GrainAlpha", grain && grain->ready ? frame->grainAlpha : 0 );
		const vec3_t words = { frame->wordsFade / width, frame->wordsEnd / width, frame->wordsBrightest };
		set3( finishShader, "u_Words", words );
		if( frame->wordsEnd > 0 )
			GL_BindMultiTexture( GL_TEXTURE2, GL_TEXTURE_2D, mask.texture );
		GL_BindMultiTexture( GL_TEXTURE0, GL_TEXTURE_2D, canvas.texture );
		wholeTarget();
		drawVertexes( finishShader );

		qglBindBuffer( GL_ARRAY_BUFFER, 0 );
		if( vao )
			qglBindVertexArray( 0 );
		else
			qglDisableVertexAttribArray( ATTR_INDEX_LIGHTCOORD );
		GL_BindNullTextures();
		GL_BindNullProgram();
		backEnd.projection2D = false;
		tess.shader = nullptr;			// forces a new surface
		return true;
	}
}


void R_ShutdownBackdrop()
{
	for( picture_t &picture : pictures )
	{
		if( picture.coming.valid() )
			picture.coming.wait();
		deleteTexture( picture.texture );
	}
	pictures.clear();
	for( GLuint &skin : skins )
		deleteTexture( skin );
	skins.clear();
	for( const loadedModel_t &model : models )
	{
		for( const GLuint buffer : { model.vertexes, model.texCoords, model.indexes } )
		{
			if( buffer )
				qglDeleteBuffers( 1, &buffer );
		}
	}
	models.clear();

	if( !started )
		return;
	if( stream )
		qglDeleteBuffers( 1, &stream );
	if( vao )
		qglDeleteVertexArrays( 1, &vao );
	GL_BindNullFramebuffers();
	for( target_t *target : { &canvas, &nextCanvas, &mask, &blurred, &layer } )
		deleteTarget( *target );
	if( layerSamples )
		qglDeleteFramebuffers( 1, &layerSamples );
	if( layerColour )
		qglDeleteRenderbuffers( 1, &layerColour );
	if( layerDepth )
		qglDeleteRenderbuffers( 1, &layerDepth );
	stream = vao = layerSamples = layerColour = layerDepth = 0;
	for( ShaderProgram *shader : { &pictureShader, &strokeShader, &blurShader, &finishShader, &vehicleShader, &fuelShader } )
	{
		if( shader->program )
			shader->deleteGPUShader();
		*shader = ShaderProgram{};
	}
	started = false;
}


backdropExport_t R_BackdropExport()
{
	return { newPicture, pictureReady, freePicture, pictureColours, newSkin, newModel, drawFrame };
}
