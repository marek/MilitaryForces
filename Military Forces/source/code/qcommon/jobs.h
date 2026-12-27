#ifndef __JOBS_H__
#define __JOBS_H__

#include <functional>
#include <string>

// each item must only write its own data
class Jobs
{
public:
	// main thread counts too
	static constexpr int mostThreads = 16;

	static void init();
	static void shutdown();
	// main thread only, any order. allCores = while nothing else runs, like loading a map
	static void forEach( int count, const std::function<void( int )>& work, bool allCores = false );
	static int thread();
	static bool working();

	// printed after the loop
	static void printLater( const char* text );

	// thrown again on the main thread
	struct Error
	{
		int			code;
		std::string	message;
	};
};

#endif
