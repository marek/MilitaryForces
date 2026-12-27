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

#include "../game/q_shared.h"
#include "qcommon.h"
#include "release_assets.h"
#include "json.h"
#include "sealed_pack.h"

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <system_error>

namespace fs = std::filesystem;

namespace
{
	constexpr const char	*LIST = "assets.json";
	constexpr const char	*PACK = ".pk3";
	constexpr const char	*ADDRESS = "https://";
	constexpr const char	*TEST_ADDRESS = "http://127.0.0.1:";
	constexpr size_t		SHA256_DIGITS = 64;
	constexpr unsigned		LONGEST_VALUE = 1024;

	std::vector<releaseAsset_t>	missingAssets;
	std::string					folderForDownloads;

	std::string textOf( const char *at, const char *end, const char *name )
	{
		char value[LONGEST_VALUE] = "";
		if( const char *found = JSON_ObjectGetNamedValue( at, end, name ) )
			JSON_ValueGetString( found, end, value, sizeof( value ) );
		return value;
	}

	bool isHex( const std::string &s, size_t digits )
	{
		return s.size() == digits && s.find_first_not_of( "0123456789abcdef" ) == std::string::npos;
	}

	// no paths, files stay in mfdata
	bool isPackName( const std::string &s )
	{
		return s.size() > strlen( PACK ) && s.ends_with( PACK )
			&& s.find_first_not_of( "abcdefghijklmnopqrstuvwxyz0123456789_" ) == s.size() - strlen( PACK );
	}

	bool isUsable( const releaseAsset_t &a )
	{
		return isPackName( a.file ) && a.size > 0 && isHex( a.sha256, SHA256_DIGITS ) && isHex( a.seal, 2 * SEAL_ID_SIZE )
			&& ( a.url.starts_with( ADDRESS ) || a.url.starts_with( TEST_ADDRESS ) );
	}

	std::vector<releaseAsset_t> readList( const fs::path &path )
	{
		std::ifstream in( path, std::ios::binary );
		const std::string text{ std::istreambuf_iterator<char>( in ), {} };
		const char *end = text.data() + text.size();
		std::vector<releaseAsset_t> all;

		const char *list = text.empty() ? nullptr : JSON_ObjectGetNamedValue( text.data(), end, "assets" );
		for( const char *at = list ? JSON_ArrayGetFirstValue( list, end ) : nullptr; at; at = JSON_ArrayGetNextValue( at, end ) )
		{
			const char *size = JSON_ObjectGetNamedValue( at, end, "size" );
			releaseAsset_t a = { .name = textOf( at, end, "name" ), .file = textOf( at, end, "file" ), .url = textOf( at, end, "url" ),
				.size = size ? static_cast<int64_t>( JSON_ValueGetDouble( size, end ) ) : 0, .sha256 = textOf( at, end, "sha256" ), .seal = textOf( at, end, "seal" ) };
			if( isUsable( a ) )
				all.push_back( std::move( a ) );
			else
				Common::printf( S_COLOR_YELLOW "WARNING: %s: bad entry \"%s\"\n", LIST, a.file.c_str() );
		}
		return all;
	}

	std::string sealOf( const fs::path &path )
	{
		std::ifstream in( path, std::ios::binary );
		std::array<char, SEAL_ID_AT + SEAL_ID_SIZE> head;
		if( !in.read( head.data(), head.size() ) )
			return {};
		std::string hex;
		for( size_t i = SEAL_ID_AT; i < head.size(); i++ )
			hex += va( "%02x", static_cast<unsigned char>( head[i] ) );
		return hex;
	}

	bool isAsset( const fs::path &path, const releaseAsset_t &a )
	{
		std::error_code error;
		return fs::file_size( path, error ) == static_cast<uintmax_t>( a.size ) && !error && sealOf( path ) == a.seal;
	}

	std::vector<fs::path> packsIn( const fs::path &folder )
	{
		std::vector<fs::path> found;
		std::error_code error;
		for( fs::directory_iterator i( folder, error ), end; !error && i != end; i.increment( error ) )
		{
			const std::string name = i->path().filename().string();
			if( name.ends_with( PACK ) || name.ends_with( std::string( PACK ) + ReleaseAssets::FINISHED ) )
				found.push_back( i->path() );
		}
		return found;
	}

	void removeOldParts()
	{
		std::error_code error;
		std::vector<fs::path> old;
		for( fs::directory_iterator i( folderForDownloads, error ), end; !error && i != end; i.increment( error ) )
		{
			const std::string name = i->path().filename().string();
			if( name.ends_with( ".part" ) && name.find( std::string( PACK ) + "." ) != std::string::npos
				&& std::ranges::none_of( missingAssets, [&]( const releaseAsset_t &a ) { return name == a.partName(); } ) )
				old.push_back( i->path() );
		}
		for( const fs::path &path : old )
			fs::remove( path, error );
	}

	bool findAsset( const releaseAsset_t &a, const std::vector<fs::path> &folders )
	{
		for( const fs::path &folder : folders )
		{
			const fs::path wanted = folder / a.file;
			if( isAsset( wanted, a ) )
				return true;
			for( const fs::path &path : packsIn( folder ) )
			{
				if( !isAsset( path, a ) )
					continue;
				std::error_code error;
				fs::rename( path, wanted, error );
				if( !error )
					Common::printf( "%s is now %s\n", path.filename().string().c_str(), a.file.c_str() );
				// read-only folder: works under any name
				if( !error || path.extension() == PACK )
					return true;
			}
		}
		return false;
	}
}

namespace ReleaseAssets
{
	void prepare( const std::vector<std::string> &folders, const std::string &downloadFolder )
	{
		folderForDownloads = downloadFolder;
		missingAssets.clear();

		const std::vector<fs::path> paths( folders.begin(), folders.end() );
		for( const fs::path &folder : paths )
		{
			const std::vector<releaseAsset_t> wanted = readList( folder / LIST );
			if( wanted.empty() )
				continue;
			std::ranges::copy_if( wanted, std::back_inserter( missingAssets ), [&]( const releaseAsset_t &a ) { return !findAsset( a, paths ); } );
			break;
		}
		removeOldParts();
		complete();
	}

	bool complete()
	{
		for( const releaseAsset_t &a : missingAssets )
			Common::printf( S_COLOR_YELLOW "%s is missing: %s\n", a.file.c_str(), a.url.c_str() );
		if( !missingAssets.empty() )
			Common::printf( S_COLOR_YELLOW "Start the game to download it, or put it into %s\n", folderForDownloads.c_str() );
		return missingAssets.empty();
	}

	const std::vector<releaseAsset_t> &missing() { return missingAssets; }
	const std::string &downloadFolder() { return folderForDownloads; }
}
