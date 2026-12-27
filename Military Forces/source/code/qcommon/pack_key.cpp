#include "sealed_pack.h"
#include "pack_key_data.h"

#include <cstddef>
#include <string_view>

// pack_key_data.h is made by cmake/utils/gen_pack_key.py
// this only hides the key, it's not safe

void PackKeys::embedded()
{
	static bool done = false;
	if ( done ) {
		return;
	}
	done = true;

	unsigned char key[MF_PACK_KEY_CAP];
	const size_t length = mf_pack_key_unpack( key );
	if ( length > 0 && length <= sizeof( key ) ) {
		parse( std::string_view( reinterpret_cast<const char *>( key ), length ) );
	}

	// volatile, else the compiler skips this
	volatile unsigned char *wipe = key;
	for ( size_t i = 0; i < sizeof( key ); i++ ) {
		wipe[i] = 0;
	}
}
