#include "ui_local.h"
#include "ui_backdrop.h"
#include "../qcommon/file_system.h"

#include <chrono>
#include <random>
#include <set>

namespace
{
	using namespace Backdrop;

	constexpr double WORDS_FADE = .8, WORDS_END = 1.5;	// dark area behind the menu text: where it starts to fade / where it ends, as multiples of the text width
	constexpr double WORDS_BRIGHTEST = .24;				// brightest level allowed behind the menu text, 0 to 1
	constexpr double FADE = 3;							// seconds to blend from one scene to the next
	constexpr double DRIFT = .06;						// extra size of the painting so that it can move, as a fraction of the screen
	constexpr double PLATE_W = 1920, PLATE_H = 1080;
	constexpr double GRAIN = .09, GRAIN_FPS = 24;
	constexpr int GRAIN_SIZE = 512;
	constexpr double LONGEST_FRAME = .25;				// seconds, a longer pause between frames counts as this much so that the scene does not jump
	constexpr const char *GRAIN_PICTURE = "grain.png";
	constexpr const char *FOLDER = "menu/backdrop/";

	enum class state_t { UNKNOWN, READY, MISSING };

	state_t									state = state_t::UNKNOWN;
	std::vector<std::unique_ptr<scene_t>>	scenes;
	std::map<std::string, int>				pictures;	// picture number for each picture key
	std::vector<const scene_t *>			queue, lastPass;
	const scene_t							*current, *next;
	double									since;		// seconds since the current scene started
	std::chrono::steady_clock::time_point	lastDrawn;
	long long								grainTick;
	int										grainAt[2];
	bool									held;
	Canvas									canvas, nextCanvas;

	int below( int count )
	{
		static std::mt19937 chance{ std::random_device{}() };
		return static_cast<int>( chance() % static_cast<unsigned int>( count ) );
	}

	const scene_t *nextScene()
	{
		if( queue.empty() )
		{
			int eras = 0;
			for( const auto &scene : scenes )
				eras = std::max( eras, scene->era + 1 );
			for( int era = 0; era < eras; era++ )
			{
				std::vector<const scene_t *> others, fresh;
				for( const auto &scene : scenes )
				{
					if( scene->era != era )
						continue;
					if( scene->core )
						queue.push_back( scene.get() );
					else
					{
						others.push_back( scene.get() );
						if( std::ranges::find( lastPass, scene.get() ) == lastPass.end() )
							fresh.push_back( scene.get() );
					}
				}
				const auto &pool = fresh.empty() ? others : fresh;
				if( !pool.empty() )
					queue.push_back( pool[below( static_cast<int>( pool.size() ) )] );
			}
			lastPass = queue;
		}
		const scene_t *scene = queue.front();
		queue.erase( queue.begin() );
		return scene;
	}

	void loadPicture( const pictureWanted_t &wanted )
	{
		const std::string key = wanted.key();
		if( pictures.contains( key ) )
			return;
		std::vector<std::array<float, 2>> outline;
		for( const two_t &point : wanted.outline )
			outline.push_back( { static_cast<float>( point[0] ), static_cast<float>( point[1] ) } );
		const backdropCut_t cut = { reinterpret_cast<const vec2_t *>( outline.data() ), static_cast<int>( outline.size() ), static_cast<float>( wanted.solid ), static_cast<float>( wanted.clear ) };
		pictures[key] = refExport.backdrop.Picture( ( FOLDER + wanted.name ).c_str(), outline.empty() ? nullptr : &cut, wanted.plain );
	}

	void loadPictures()
	{
		std::set<std::string> kept = { GRAIN_PICTURE };
		kept.insert( std::begin( SOFT_PICTURES ), std::end( SOFT_PICTURES ) );
		kept.insert( std::begin( FUEL_PICTURES ), std::end( FUEL_PICTURES ) );
		for( const scene_t *scene : { current, next } )
		{
			for( const pictureWanted_t &wanted : scene->wants() )
				kept.insert( wanted.key() );
		}
		std::erase_if( pictures, [&]( const auto &picture ) {
			if( kept.contains( picture.first ) )
				return false;
			refExport.backdrop.Free( picture.second );
			return true;
		} );
		for( const scene_t *scene : { current, next } )
		{
			for( const pictureWanted_t &wanted : scene->wants() )
				loadPicture( wanted );
		}
	}

	void waitFor( const scene_t &scene )
	{
		for( const pictureWanted_t &wanted : scene.wants() )
			refExport.backdrop.Ready( pictures[wanted.key()], true );
	}

	void show( const scene_t *scene, const scene_t *after, double at )
	{
		current = scene;
		next = after;
		since = at;
		loadPictures();
		waitFor( *current );
		Common::dPrintf( "Backdrop: %s, then %s\n", current->id.c_str(), next->id.c_str() );
	}

	void load()
	{
		state = state_t::MISSING;
		if( !refExport.backdrop.Draw )
			return;
		if( scenes.empty() )
		{
			const FileData file( va( "%sscenes.json", FOLDER ) );
			if( !file )
				return;
			const char *text = static_cast<const char *>( file.data() );
			for( const Json &data : Json( text, text + file.length() )["scenes"].list() )
			{
				if( !data["ready"].truth( true ) )
					continue;
				if( std::unique_ptr<scene_t> scene = newScene( data ) )
					scenes.push_back( std::move( scene ) );
				else
					Common::printf( S_COLOR_YELLOW "Backdrop: scene %s has a layer that is not known here\n", std::string( data["id"].text() ).c_str() );
			}
		}
		if( scenes.empty() || !loadShapes() )
			return;

		loadPicture( { GRAIN_PICTURE } );
		for( const char *name : SOFT_PICTURES )
			loadPicture( { name, true } );
		for( const char *name : FUEL_PICTURES )
			loadPicture( { name, true } );
		for( const auto &[key, number] : pictures )
		{
			if( !refExport.backdrop.Ready( number, true ) )
				return;
		}
		state = state_t::READY;
	}

	two_t shaken( const shake_t &k, double t )
	{
		two_t sum = {};
		for( const double at : k.at )
		{
			const double s = t - at, a = k.far * std::exp( -s / k.dies );
			if( s <= 0 || s > k.dies * 8 )
				continue;
			sum[0] += a * ( .6 * std::sin( s * TURN * 7.3 ) + .4 * std::sin( s * TURN * 12.1 + 1 ) );
			sum[1] += a * ( .65 * std::cos( s * TURN * 8.9 ) + .35 * std::sin( s * TURN * 14.3 ) ) * smooth( s / .02 );
		}
		return sum;
	}

	void put( Canvas &c, const scene_t &scene, double t )
	{
		const glconfig_t &config = uiInfo.uiUtils.dc_->glConfig_;
		const double k = clamp( t / ( scene.hold + FADE ), 0, 1 );
		const double s = std::max( config.vidWidth / PLATE_W, config.vidHeight / PLATE_H ) * ( 1 + DRIFT ) * mix( scene.zoom[0], scene.zoom[1], k ), w = PLATE_W * s, h = PLATE_H * s;
		const double overW = config.vidWidth - w, overH = config.vidHeight - h;
		const two_t jolt = shaken( scene.shake, t );
		c.begin( clamp( overW * mix( scene.from[0], scene.to[0], k ) + jolt[0] * w, overW, 0 ), clamp( overH * mix( scene.from[1], scene.to[1], k ) + jolt[1] * w, overH, 0 ), w, h );
		for( const auto &layer : scene.layers )
			layer->draw( c, t, scene );
	}
}

namespace Backdrop
{
	int pictureNumber( const std::string &key )
	{
		const auto found = pictures.find( key );
		return found == pictures.end() ? 0 : found->second;
	}

	three_t sampled( const std::string &picture, double x, double y, int reach )
	{
		const byte *colours = refExport.backdrop.Colours( pictureNumber( picture ) );
		if( !colours )
			return DUST;
		three_t sum = {};
		int count = 0;
		for( int j = -reach; j <= reach; j++ )
		{
			for( int i = -reach; i <= reach; i++, count++ )
			{
				const int px = static_cast<int>( clamp( std::floor( x * BACKDROP_COLOURS_W + .5 ) + i, 0, BACKDROP_COLOURS_W - 1 ) );
				const int py = static_cast<int>( clamp( std::floor( y * BACKDROP_COLOURS_H + .5 ) + j, 0, BACKDROP_COLOURS_H - 1 ) );
				for( int k = 0; k < 3; k++ )
					sum[k] += colours[3 * ( py * BACKDROP_COLOURS_W + px ) + k];
			}
		}
		for( double &v : sum )
			v /= count * 255.0;
		return sum;
	}

	bool draw( double words )
	{
		if( state == state_t::UNKNOWN )
			load();
		if( state != state_t::READY )
			return false;

		const auto now = std::chrono::steady_clock::now();
		if( !current )
		{
			const scene_t *first = nextScene();
			show( first, nextScene(), 0 );
		}
		else if( !held )
			since += std::min( std::chrono::duration<double>( now - lastDrawn ).count(), LONGEST_FRAME );
		lastDrawn = now;

		if( !held && since >= current->hold + FADE )
		{
			const scene_t *after = nextScene();
			show( next, after, since - current->hold );
		}
		for( const pictureWanted_t &wanted : next->wants() )
			refExport.backdrop.Ready( pictures[wanted.key()], false );

		backdropFrame_t frame = {};
		put( canvas, *current, since );
		frame.scene = canvas.scene();
		if( const double into = since - current->hold; into > 0 )
		{
			waitFor( *next );
			put( nextCanvas, *next, into );
			frame.next = nextCanvas.scene();
			frame.nextShows = static_cast<float>( smooth( into / FADE ) );
		}

		frame.wordsFade = static_cast<float>( words * WORDS_FADE );
		frame.wordsEnd = static_cast<float>( words * WORDS_END );
		frame.wordsBrightest = static_cast<float>( WORDS_BRIGHTEST );

		if( !held )
		{
			const long long tick = static_cast<long long>( std::chrono::duration<double>( now.time_since_epoch() ).count() * GRAIN_FPS );
			if( tick != grainTick )
			{
				grainTick = tick;
				grainAt[0] = below( GRAIN_SIZE );
				grainAt[1] = below( GRAIN_SIZE );
			}
			frame.grain = pictureNumber( GRAIN_PICTURE );
			frame.grainX = grainAt[0];
			frame.grainY = grainAt[1];
			frame.grainAlpha = static_cast<float>( GRAIN );
		}
		if( !refExport.backdrop.Draw( &frame ) )
			state = state_t::MISSING;
		return state == state_t::READY;
	}

	void forget()
	{
		state = state_t::UNKNOWN;
		pictures.clear();
		forgetShapes();
		queue.clear();
		current = next = nullptr;
		held = false;
	}

	void hold( const char *id, double second, const char *nextId )
	{
		if( state == state_t::UNKNOWN )
			load();
		if( state != state_t::READY )
			return;
		const auto find = []( const char *name ) {
			const auto found = std::ranges::find_if( scenes, [name]( const auto &scene ) { return scene->id == name; } );
			return found == scenes.end() ? nullptr : found->get();
		};
		const scene_t *scene = find( id ), *after = find( nextId );
		held = scene != nullptr;
		if( held )
			show( scene, after ? after : nextScene(), second );
	}
}
