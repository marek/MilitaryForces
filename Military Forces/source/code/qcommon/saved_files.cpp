#include "../game/q_shared.h"
#include "qcommon.h"
#include "saved_files.h"

#include <algorithm>
#include <condition_variable>
#include <deque>
#include <filesystem>
#include <mutex>
#include <string>
#include <thread>
#include <vector>
#include <zlib.h>

constexpr unsigned int MAX_WRITERS = 8;
constexpr size_t MAX_WAITING_BYTES = size_t( 1 ) << 30;		// the game waits while more data than this is not written yet

struct savedSize_t
{
	uint32_t	packed;		// size on the disk in bytes
	uint32_t	crc;		// of the data after unpacking
	uint32_t	sealed;
	SavedSeal::Proof	proof;
};

struct SavedFile
{
	std::filesystem::path	path;
	std::vector<byte>		head;
	std::unique_ptr<byte[]>	data;
	uint32_t				length;
};

static std::filesystem::path savedPath( const char *qpath )
{
	return FileSystem::buildOSPath( CvarSystem::variableString( "fs_homedatapath" ), BASEGAME, qpath );
}

static std::unique_ptr<byte[]> pack( const byte *data, uint32_t length, uint32_t *packed )
{
	z_stream z{};
	if ( deflateInit2( &z, Z_BEST_SPEED, Z_DEFLATED, -MAX_WBITS, MAX_MEM_LEVEL, Z_DEFAULT_STRATEGY ) != Z_OK ) {
		return nullptr;
	}
	const uLong most = deflateBound( &z, length );
	auto to = std::make_unique_for_overwrite<byte[]>( most );
	z.next_in = const_cast<Bytef *>( data );
	z.avail_in = length;
	z.next_out = to.get();
	z.avail_out = static_cast<uInt>( most );
	const int end = deflate( &z, Z_FINISH );
	*packed = static_cast<uint32_t>( z.total_out );
	deflateEnd( &z );
	return end == Z_STREAM_END ? std::move( to ) : nullptr;
}

// written beside the old file and then renamed, so a file is never half written
static void writeFile( const SavedFile &file )
{
	savedSize_t size = {};
	const auto packed = pack( file.data.get(), file.length, &size.packed );
	if ( !packed ) {
		return;
	}
	size.crc = static_cast<uint32_t>( crc32( 0, file.data.get(), file.length ) );
	size.sealed = SavedSeal::ready();
	if ( size.sealed ) {
		size.proof = SavedSeal::lock( packed.get(), size.packed );
	}

	std::error_code failed;
	std::filesystem::path part = file.path;
	part += ".part";
	std::filesystem::create_directories( file.path.parent_path(), failed );

	FILE *f = System::fileOpen( part.string().c_str(), "wb" );
	if ( !f ) {
		return;
	}
	const bool whole = fwrite( file.head.data(), 1, file.head.size(), f ) == file.head.size()
		&& fwrite( &size, sizeof( size ), 1, f ) == 1
		&& fwrite( packed.get(), 1, size.packed, f ) == size.packed;
	if ( fclose( f ) == 0 && whole ) {
		std::filesystem::rename( part, file.path, failed );
	} else {
		std::filesystem::remove( part, failed );
	}
}

namespace {

class Writers
{
public:
	~Writers()
	{
		{
			std::lock_guard lock( mutex_ );
			closing_ = true;
		}
		wake_.notify_all();
		for ( std::thread &t : threads_ ) {
			t.join();
		}
	}

	void add( SavedFile file )
	{
		std::unique_lock lock( mutex_ );
		written_.wait( lock, [this] { return waitingBytes_ < MAX_WAITING_BYTES; } );
		waitingBytes_ += file.length;
		waiting_.push_back( std::move( file ) );
		if ( threads_.empty() ) {
			const unsigned int count = std::clamp( std::thread::hardware_concurrency(), 2u, MAX_WRITERS + 1 ) - 1;
			for ( unsigned int i = 0; i < count; i++ ) {
				threads_.emplace_back( [this] { work(); } );
			}
		}
		lock.unlock();
		wake_.notify_one();
	}

private:
	void work()
	{
		std::unique_lock lock( mutex_ );
		for ( ;; ) {
			wake_.wait( lock, [this] { return closing_ || !waiting_.empty(); } );
			if ( closing_ ) {
				return;		// files not written yet are made again at the next start
			}
			SavedFile file = std::move( waiting_.front() );
			waiting_.pop_front();
			lock.unlock();
			writeFile( file );
			file.data.reset();
			lock.lock();
			waitingBytes_ -= file.length;
			written_.notify_all();
		}
	}

	std::mutex					mutex_;
	std::condition_variable		wake_, written_;
	std::deque<SavedFile>		waiting_;
	std::vector<std::thread>	threads_;		// started on first use
	size_t						waitingBytes_ = 0;
	bool						closing_ = false;
};

Writers writers;

}

void SavedFiles::write( const char *qpath, const void *head, int headSize, std::unique_ptr<byte[]> data, uint32_t length )
{
	const byte *h = static_cast<const byte *>( head );
	writers.add( { savedPath( qpath ), std::vector<byte>( h, h + headSize ), std::move( data ), length } );
}

bool SavedFiles::readHead( const char *qpath, void *head, int headSize )
{
	FILE *f = System::fileOpen( savedPath( qpath ).string().c_str(), "rb" );
	if ( !f ) {
		return false;
	}
	const bool whole = fread( head, 1, headSize, f ) == static_cast<size_t>( headSize );
	fclose( f );
	return whole;
}

BackgroundReads::Handle SavedFiles::readData( const char *qpath, int headSize, uint32_t length )
{
	const std::string path = savedPath( qpath ).string();
	std::error_code failed;
	const auto onDisk = std::filesystem::file_size( path, failed );
	savedSize_t size;

	FILE *f = failed ? nullptr : System::fileOpen( path.c_str(), "rb" );
	if ( !f ) {
		return nullptr;
	}
	const bool sound = fseek( f, headSize, SEEK_SET ) == 0 && fread( &size, sizeof( size ), 1, f ) == 1
		&& onDisk == headSize + sizeof( size ) + static_cast<uintmax_t>( size.packed );
	fclose( f );
	if ( !sound || size.sealed != static_cast<uint32_t>( SavedSeal::ready() ) ) {
		return nullptr;
	}
	return BackgroundReads::start( { .file = path, .proof = size.sealed ? std::optional( size.proof ) : std::nullopt, .offset = static_cast<long>( headSize + sizeof( size ) ), .packed = size.packed,
		.length = length, .crc = size.crc, .deflated = true, .checked = true } );
}
