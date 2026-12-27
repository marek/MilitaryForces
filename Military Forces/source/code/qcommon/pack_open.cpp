#include "../game/q_shared.h"
#include "qcommon.h"
#ifdef USE_INTERNAL_ZLIB
#include "zlib.h"
#else
#include <zlib.h>
#endif
#include "ioapi.h"
#include "pack_open.h"
#include "sealed_pack.h"

#include <climits>
#include <map>

namespace {

std::map<std::string, std::shared_ptr<const PackSeal>> seals;		// seals of the sealed paks, by file name

struct SealedStream
{
	SealedFile	file;
	std::string	name;
	int64_t		at = 0;
	bool		told = false;
};

struct Opening
{
	FILE							*file;
	std::shared_ptr<const PackSeal>	seal;
};

voidpf ZCALLBACK openSealed( voidpf opaque, const char *filename, int )
{
	Opening &o = *static_cast<Opening *>( opaque );
	return new SealedStream{ .file{ o.file, o.seal }, .name = filename };
}

uLong ZCALLBACK readSealed( voidpf, voidpf stream, void *buf, uLong size )
{
	SealedStream &s = *static_cast<SealedStream *>( stream );
	const size_t got = s.file.read( s.at, buf, size );
	s.at += static_cast<int64_t>( got );
	if ( s.file.damaged() >= 0 && !s.told ) {
		s.told = true;
		Common::printf( S_COLOR_YELLOW "WARNING: %s is damaged (block %lld), files in it are missing or empty\n", s.name.c_str(), static_cast<long long>( s.file.damaged() ) );
	}
	return static_cast<uLong>( got );
}

uLong ZCALLBACK writeSealed( voidpf, voidpf, const void *, uLong )
{
	return 0;
}

// zlib expects long here, which is only 32 bits on Windows
long ZCALLBACK tellSealed( voidpf, voidpf stream )
{
	const SealedStream &s = *static_cast<SealedStream *>( stream );
	return s.at > LONG_MAX ? -1 : static_cast<long>( s.at );
}

long ZCALLBACK seekSealed( voidpf, voidpf stream, uLong offset, int origin )
{
	SealedStream &s = *static_cast<SealedStream *>( stream );
	const int64_t from = origin == ZLIB_FILEFUNC_SEEK_SET ? 0 : origin == ZLIB_FILEFUNC_SEEK_CUR ? s.at : s.file.length();
	const int64_t at = from + static_cast<int64_t>( offset );
	if ( at > s.file.length() || s.file.length() > LONG_MAX ) {
		return -1;
	}
	s.at = at;
	return 0;
}

int ZCALLBACK closeSealed( voidpf, voidpf stream )
{
	delete static_cast<SealedStream *>( stream );
	return 0;
}

int ZCALLBACK errorSealed( voidpf, voidpf stream )
{
	return static_cast<SealedStream *>( stream )->file.damaged() >= 0;
}

}

unzFile PackOpen::open( const char *file, std::string &why )
{
	FILE *f = System::fileOpen( file, "rb" );
	if ( !f ) {
		why = "it cannot be read";
		return nullptr;
	}

	std::shared_ptr<const PackSeal> seal;
	uint32_t key = 0;
	const PackKind kind = PackSeal::look( f, seal, key );
	seals.erase( file );
	if ( kind == PackKind::sealed ) {
		Opening o{ f, seal };
		zlib_filefunc_def functions{ openSealed, readSealed, writeSealed, tellSealed, seekSealed, closeSealed, errorSealed, &o };
		unzFile z = unzOpen2( file, &functions );
		if ( z ) {
			seals[file] = std::move( seal );
		} else {
			why = "damaged, or too large: a pak has to stay below 2 GiB";
		}
		return z;
	}
	fclose( f );

	switch ( kind ) {
	case PackKind::noKey:
		why = va( "it is sealed and this build has no key %u for it", key );
		return nullptr;
	case PackKind::noAes:
		why = "it is sealed and this processor has no AES instructions to open it";
		return nullptr;
	case PackKind::wrongKey:
		why = va( "it is sealed and this build's key %u does not fit it", key );
		return nullptr;
	case PackKind::cutOff:
		why = "it is sealed and not whole";
		return nullptr;
	case PackKind::unknown:
		why = "it is sealed in a way this build of the game cannot read";
		return nullptr;
	case PackKind::notSigned:
		why = "it is not signed by the makers of this game";
		return nullptr;
	case PackKind::unreadable:
		why = "it cannot be read";
		return nullptr;
	default:
		break;
	}

	unzFile z = unzOpen( file );
	if ( !z ) {
		why = "damaged, or too large: a pak has to stay below 2 GiB";
	}
	return z;
}

std::shared_ptr<const PackSeal> PackOpen::sealOf( const char *file )
{
	const auto found = seals.find( file );
	return found == seals.end() ? nullptr : found->second;
}
