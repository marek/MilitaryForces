#include "jobs.h"
#include "../game/q_shared.h"
#include "qcommon.h"
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace
{
	constexpr const char* defaultWorkers = "4";

	thread_local int threadNumber = 0;
	thread_local bool inItem = false;

	std::mutex printMutex;
	std::vector<std::string> printed;

	class Pool
	{
	public:
		explicit Pool( int workers )
		{
			for( int i = 0; i < workers; i++ )
				threads_.emplace_back( [this, i] { serve( i + 1 ); } );
		}

		~Pool()
		{
			{
				const std::lock_guard lock( mutex_ );
				leaving_ = true;
			}
			wake_.notify_all();
			for( std::thread& thread : threads_ )
				thread.join();
		}

		Pool( const Pool& ) = delete;
		Pool& operator=( const Pool& ) = delete;

		void run( int count, const std::function<void( int )>& work )
		{
			{
				const std::lock_guard lock( mutex_ );
				work_ = &work;
				count_ = count;
				next_ = 0;
				busy_ = static_cast<int>( threads_.size() );
				round_++;
			}
			wake_.notify_all();
			takeItems();
			std::unique_lock lock( mutex_ );
			done_.wait( lock, [this] { return busy_ == 0; } );
			work_ = nullptr;
			if( failure_ )
				std::rethrow_exception( std::exchange( failure_, nullptr ) );
		}

	private:
		void serve( int number )
		{
			threadNumber = number;
			unsigned seen = 0;
			std::unique_lock lock( mutex_ );
			while( true )
			{
				wake_.wait( lock, [&] { return leaving_ || round_ != seen; } );
				if( leaving_ )
					return;
				seen = round_;
				lock.unlock();
				takeItems();
				lock.lock();
				if( --busy_ == 0 )
					done_.notify_one();
			}
		}

		void takeItems()
		{
			inItem = true;
			for( int i = next_++; i < count_; i = next_++ )
			{
				try
				{
					(*work_)( i );
				}
				catch( ... )
				{
					const std::lock_guard lock( mutex_ );
					if( !failure_ )
						failure_ = std::current_exception();
				}
			}
			inItem = false;
		}

		std::vector<std::thread>				threads_;
		std::mutex								mutex_;
		std::condition_variable					wake_, done_;
		const std::function<void( int )>*		work_ = nullptr;
		int										count_ = 0;
		std::atomic<int>						next_ = 0;
		int										busy_ = 0;
		unsigned								round_ = 0;
		bool									leaving_ = false;
		std::exception_ptr						failure_;
	};

	// don't free at exit, the threads may be gone
	Pool* pool = nullptr;
	cvar_t* workers = nullptr;
	int poolWorkers = 0;

	// keep one for the main thread
	int wantedWorkers( bool allCores )
	{
		const int spare = static_cast<int>( std::thread::hardware_concurrency() ) - 1;
		const int asked = workers ? workers->asInt() : 0;
		return std::clamp( allCores && asked ? spare : asked, 0, std::clamp( spare, 0, Jobs::mostThreads - 1 ) );
	}
}

void Jobs::init()
{
	workers = CvarSystem::get( "com_workers", defaultWorkers, CVAR_ARCHIVE );
}

void Jobs::shutdown()
{
	delete pool;
	pool = nullptr;
	poolWorkers = 0;
}

int Jobs::thread()
{
	return threadNumber;
}

bool Jobs::working()
{
	return inItem;
}

void Jobs::printLater( const char* text )
{
	const std::lock_guard lock( printMutex );
	printed.emplace_back( text );
}

void Jobs::forEach( int count, const std::function<void( int )>& work, bool allCores )
{
	const int wanted = wantedWorkers( allCores );
	if( wanted != poolWorkers )
	{
		shutdown();
		pool = wanted ? new Pool( wanted ) : nullptr;
		poolWorkers = wanted;
	}
	if( !pool || count < 2 || inItem )
	{
		for( int i = 0; i < count; i++ )
			work( i );
		return;
	}
	Error error;
	bool failed = false;
	try
	{
		pool->run( count, work );
	}
	catch( const Error& e )
	{
		error = e;
		failed = true;
	}
	for( const std::string& text : std::exchange( printed, {} ) )
		Common::printf( "%s", text.c_str() );
	if( failed )
		Common::error( error.code, "%s", error.message.c_str() );
}
