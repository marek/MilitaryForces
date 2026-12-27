#include "../game/q_shared.h"
#include "qcommon.h"
#include "background_reads.h"

#include <condition_variable>
#include <cstdlib>
#include <deque>
#include <mutex>
#include <thread>
#include <zlib.h>

constexpr unsigned int MAX_READERS = 16;	// more threads would only wait for the disk and the memory

struct FreeBytes { void operator()( byte *b ) const { std::free( b ); } };

struct BackgroundReads::Job
{
	FilePlace						place;
	std::unique_ptr<byte, FreeBytes>	bytes;
	bool							whole = false;
	bool							done = false;		// lock mutex_ before using it
};

static bool unpack( const byte *from, unsigned int packed, byte *to, unsigned int length )
{
	z_stream z{};
	if ( inflateInit2( &z, -MAX_WBITS ) != Z_OK ) {
		return false;
	}
	z.next_in = const_cast<Bytef *>( from );
	z.avail_in = packed;
	z.next_out = to;
	z.avail_out = length;
	const int end = inflate( &z, Z_FINISH );
	const bool whole = end == Z_STREAM_END && z.total_out == length;
	inflateEnd( &z );
	return whole;
}

static bool readStored( const FilePlace &place, byte *to, unsigned int count )
{
	FILE *f = System::fileOpen( place.file.c_str(), "rb" );
	if ( !f ) {
		return false;
	}
	if ( place.seal ) {
		return SealedFile( f, place.seal ).read( place.offset, to, count ) == count;
	}
	const bool whole = fseek( f, place.offset, SEEK_SET ) == 0 && fread( to, 1, count, f ) == count;
	fclose( f );
	return whole;
}

static bool readBytes( const FilePlace &place, byte *to )
{
	bool whole;
	if ( !place.deflated ) {
		whole = readStored( place, to, place.length );
	} else {
		std::unique_ptr<byte, FreeBytes> packed( static_cast<byte *>( std::malloc( place.packed ) ) );
		whole = packed && readStored( place, packed.get(), place.packed )
			&& ( !place.proof || SavedSeal::open( packed.get(), place.packed, *place.proof ) ) && unpack( packed.get(), place.packed, to, place.length );
	}
	return whole && ( !place.checked || crc32( 0, to, place.length ) == place.crc );
}

namespace {

class Readers
{
public:
	~Readers()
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

	void add( BackgroundReads::Handle job )
	{
		{
			std::lock_guard lock( mutex_ );
			waiting_.push_back( std::move( job ) );
			if ( threads_.empty() ) {
				const unsigned int count = std::clamp( std::thread::hardware_concurrency(), 2u, MAX_READERS + 1 ) - 1;
				for ( unsigned int i = 0; i < count; i++ ) {
					threads_.emplace_back( [this] { work(); } );
				}
			}
		}
		wake_.notify_one();
	}

	bool finished( const BackgroundReads::Handle &job, bool wait )
	{
		std::unique_lock lock( mutex_ );
		if ( wait ) {
			finished_.wait( lock, [&] { return job->done; } );
		}
		return job->done;
	}

private:
	void work()
	{
		std::unique_lock lock( mutex_ );
		for ( ;; ) {
			wake_.wait( lock, [this] { return closing_ || !waiting_.empty(); } );
			if ( closing_ ) {
				return;
			}
			BackgroundReads::Handle job = std::move( waiting_.front() );
			waiting_.pop_front();
			if ( job.use_count() > 1 ) {		// if this thread is the only user of the job, nobody needs the result
				lock.unlock();
				job->bytes.reset( static_cast<byte *>( std::malloc( std::max( job->place.length, 1u ) ) ) );
				job->whole = job->bytes && readBytes( job->place, job->bytes.get() );
				if ( job->bytes && !job->whole ) {
					std::memset( job->bytes.get(), 0, job->place.length );
				}
				lock.lock();
				job->done = true;
				finished_.notify_all();
			}
		}
	}

	std::mutex							mutex_;
	std::condition_variable				wake_, finished_;
	std::deque<BackgroundReads::Handle>	waiting_;
	std::vector<std::thread>			threads_;		// started on first use
	bool								closing_ = false;
};

Readers readers;

}

BackgroundReads::Handle BackgroundReads::start( FilePlace place )
{
	Handle job = std::make_shared<Job>();
	job->place = std::move( place );
	readers.add( job );
	return job;
}

const byte *BackgroundReads::result( const Handle &job, bool wait )
{
	if ( !readers.finished( job, wait ) ) {
		return nullptr;
	}
	if ( !job->bytes ) {
		Common::error( ERR_FATAL, "No memory for the %u bytes of a file in %s", job->place.length, job->place.file.c_str() );
	}
	return job->bytes.get();
}

bool BackgroundReads::failed( const Handle &job )
{
	return !job->whole;
}
