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

#ifndef RELEASE_ASSETS_H
#define RELEASE_ASSETS_H

#include <cstdint>
#include <string>
#include <vector>

// Large pk3s downloaded on first start, listed in mfdata/assets.json.
// Developer builds have no list and download nothing
struct releaseAsset_t
{
	std::string	name;
	std::string	file;
	std::string	url;
	int64_t		size = 0;
	std::string	sha256;
	std::string	seal;			// salt of the encrypted pk3, identifies the file

	std::string partName() const { return file + "." + seal + ".part"; }
};

namespace ReleaseAssets
{
	inline constexpr const char *FINISHED = ".new";		// open pk3s cannot be replaced, renamed on restart

	// call before pk3s are opened
	void prepare( const std::vector<std::string> &folders, const std::string &downloadFolder );

	const std::vector<releaseAsset_t> &missing();
	bool complete();		// prints what is missing
	const std::string &downloadFolder();
}

#endif
