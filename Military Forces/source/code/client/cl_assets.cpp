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

#include "client.h"
#include "cl_assets.h"
#include "../qcommon/release_assets.h"

#include <sodium.h>

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <memory>
#include <system_error>
#include <thread>
#include <vector>

namespace fs = std::filesystem;
using std::chrono::steady_clock;

namespace
{
	enum assetState_t { ASSETS_COMPLETE, ASSETS_MISSING, ASSETS_DOWNLOADING, ASSETS_FAILED };

	constexpr const char	*STATE_CVAR = "ui_assets", *LINE_CVAR = "ui_assetsLine", *PART_CVAR = "ui_assetsPart";
	constexpr int			TRIES = 5;
	constexpr auto			PAUSE = std::chrono::seconds( 3 );
	constexpr auto			LINE_EVERY = std::chrono::milliseconds( 250 );
	constexpr size_t		HASH_BLOCK = 1 << 20;
	constexpr int64_t		SPARE_DISK = 200'000'000;
	constexpr double		GB = 1e9, MB = 1e6;

	int64_t sizeOf( const fs::path &path )
	{
		std::error_code none;
		const uintmax_t size = fs::file_size( path, none );
		return none ? 0 : static_cast<int64_t>( size );
	}

	// runs on its own thread: no va, console or zone
	class Work
	{
	public:
		Work( std::vector<releaseAsset_t> assets, fs::path folder ) : assets_( std::move( assets ) ), folder_( std::move( folder ) )
		{
			for( const releaseAsset_t &a : assets_ )
				total += a.size;
			thread_ = std::thread( [this] { run(); } );
		}
		~Work()
		{
			stop_ = true;
#ifdef USE_HTTP
			HttpDownload::abortFetch();
#endif
			thread_.join();
		}

		std::atomic<int64_t>	done = 0, received = 0;
		int64_t					total = 0;
		std::atomic<bool>		ended = false, checking = false;
		std::string				error;

	private:
		void run()
		{
			for( const releaseAsset_t &a : assets_ )
			{
				if( !get( a ) )
					break;
			}
			ended = true;
		}

		bool get( const releaseAsset_t &a )
		{
			const fs::path part = folder_ / a.partName();
			const int64_t before = done;
			std::error_code failed;

			if( sizeOf( part ) > a.size )
				fs::remove( part, failed );
			done = before + sizeOf( part );
			for( int tries = 0; sizeOf( part ) < a.size; )
			{
				const int64_t from = sizeOf( part );
				if( const auto room = fs::space( folder_, failed ); !failed && static_cast<int64_t>( room.available ) < a.size - from + SPARE_DISK )
					return fail( "The disk is full" );
				done = before + from;

				std::ofstream out( part, std::ios::binary | std::ios::app );
				if( !out )
					return fail( "The game folder cannot be written" );
				std::string why;
#ifdef USE_HTTP
				HttpDownload::fetch( a.url, from, why, [&]( const char *data, size_t size ) {
					if( stop_ || done + static_cast<int64_t>( size ) > before + a.size || !out.write( data, static_cast<std::streamsize>( size ) ) )
						return false;
					done += static_cast<int64_t>( size );
					received += static_cast<int64_t>( size );
					return true;
				} );
#endif
				out.close();
				if( stop_ )
					return false;
				tries = sizeOf( part ) > from ? 0 : tries + 1;
				if( sizeOf( part ) < a.size )
				{
					if( tries >= TRIES )
						return fail( why.empty() ? "The download has stopped" : why );
					for( auto until = steady_clock::now() + PAUSE; !stop_ && steady_clock::now() < until; )
						std::this_thread::sleep_for( LINE_EVERY );
					if( stop_ )
						return false;
				}
			}

			checking = true;
			const bool good = checksum( part ) == a.sha256;
			checking = false;
			if( stop_ )
				return false;
			if( !good )
			{
				fs::remove( part, failed );
				return fail( a.name + " is damaged, please download it again" );
			}
			fs::rename( part, folder_ / ( a.file + ReleaseAssets::FINISHED ), failed );
			if( failed )
				return fail( "The game folder cannot be written" );
			done = before + a.size;
			return true;
		}

		std::string checksum( const fs::path &path ) const
		{
			std::ifstream in( path, std::ios::binary );
			std::vector<char> block( HASH_BLOCK );
			crypto_hash_sha256_state state;
			crypto_hash_sha256_init( &state );
			while( in && !stop_ )
			{
				in.read( block.data(), static_cast<std::streamsize>( block.size() ) );
				crypto_hash_sha256_update( &state, reinterpret_cast<const unsigned char *>( block.data() ), static_cast<unsigned long long>( in.gcount() ) );
			}
			std::array<unsigned char, crypto_hash_sha256_BYTES> sum;
			crypto_hash_sha256_final( &state, sum.data() );
			std::array<char, 2 * crypto_hash_sha256_BYTES + 1> hex;
			return sodium_bin2hex( hex.data(), hex.size(), sum.data(), sum.size() );
		}

		bool fail( std::string why )
		{
			error = std::move( why );
			return false;
		}

		const std::vector<releaseAsset_t>	assets_;
		const fs::path						folder_;
		std::atomic<bool>					stop_ = false;
		std::thread							thread_;
	};

	std::unique_ptr<Work>		work;
	steady_clock::time_point	lineAt, rateAt;
	int64_t						rateFrom = 0;
	double						rate = 0;

	void show( assetState_t state, const char *line )
	{
		CvarSystem::set( STATE_CVAR, va( "%d", state ) );
		CvarSystem::set( LINE_CVAR, line );
	}

	void showMissing()
	{
		int64_t size = 0;
		std::string names;
		for( const releaseAsset_t &a : ReleaseAssets::missing() )
		{
			size += std::max<int64_t>( a.size - sizeOf( fs::path( ReleaseAssets::downloadFolder() ) / a.partName() ), 0 );
			names += ( names.empty() ? "" : ", " ) + a.name;
		}
		if( !names.empty() )
			show( ASSETS_MISSING, va( "The game needs %.1f GB more: %s", size / GB, names.c_str() ) );
		else
			show( ASSETS_COMPLETE, "" );
	}

	void showProgress()
	{
		const auto now = steady_clock::now();
		if( now - lineAt < LINE_EVERY )
			return;
		lineAt = now;
		const int64_t done = work->done, received = work->received;
		CvarSystem::set( PART_CVAR, va( "%.4f", static_cast<double>( done ) / work->total ) );
		if( const double seconds = std::chrono::duration<double>( now - rateAt ).count(); seconds >= 2 )
		{
			const double newest = ( received - rateFrom ) / seconds;
			rate = rate > 0 ? 0.7 * rate + 0.3 * newest : newest;
			rateAt = now;
			rateFrom = received;
		}
		if( work->checking )
			show( ASSETS_DOWNLOADING, "Checking the files..." );
		else
		{
			const std::string left = rate > MB / 10 ? va( ", %.1f MB/s, %d min left", rate / MB, static_cast<int>( ( work->total - done ) / rate / 60 ) + 1 ) : "";
			show( ASSETS_DOWNLOADING, va( "%.2f of %.2f GB%s", done / GB, work->total / GB, left.c_str() ) );
		}
	}

	void download_f()
	{
		if( work || ReleaseAssets::missing().empty() )
			return;
#ifdef USE_HTTP
		if( HttpDownload::available() )
		{
			lineAt = {};
			rateAt = steady_clock::now();
			rateFrom = 0;
			rate = 0;
			work = std::make_unique<Work>( ReleaseAssets::missing(), ReleaseAssets::downloadFolder() );
			showProgress();
			return;
		}
#endif
		show( ASSETS_FAILED, "libcurl is not installed. Please install it and try again." );
	}

	void cancel_f()
	{
		work.reset();
		showMissing();
	}
}

void AssetDownload::init()
{
	CommandSystem::addCommand( "assets_download", download_f );
	CommandSystem::addCommand( "assets_cancel", cancel_f );
	CvarSystem::get( STATE_CVAR, "0", CVAR_ROM );
	CvarSystem::get( LINE_CVAR, "", CVAR_ROM );
	CvarSystem::get( PART_CVAR, "0", CVAR_ROM );
	showMissing();
}

void AssetDownload::shutdown()
{
	work.reset();
	CommandSystem::removeCommand( "assets_download" );
	CommandSystem::removeCommand( "assets_cancel" );
}

void AssetDownload::frame()
{
	if( !work )
		return;
	if( !work->ended )
	{
		showProgress();
		return;
	}
	if( clc.state != CA_DISCONNECTED )
		return;
	const std::string error = work->error;
	work.reset();
	if( !error.empty() )
	{
		Common::printf( S_COLOR_YELLOW "Download of the game data: %s\n", error.c_str() );
		show( ASSETS_FAILED, error.c_str() );
		return;
	}
	FileSystem::restart( clc.checksumFeed );
	showMissing();
	CommandBuffer::executeText( EXEC_INSERT, "vid_restart\n" );
}
