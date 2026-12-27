#ifndef BACKGROUND_READS_H
#define BACKGROUND_READS_H

#include "sealed_pack.h"

#include <memory>
#include <optional>
#include <string>
#include <vector>

// where the data of one file is on the disk
struct FilePlace
{
	std::string		file;				// path of the pak, or of the file itself if it is not in a pak
	std::shared_ptr<const PackSeal> seal;	// if set, offset is inside the pk3
	std::optional<SavedSeal::Proof> proof;	// if set, the packed data is encrypted by SavedSeal
	long			offset = 0;
	unsigned int	packed = 0;			// size on the disk in bytes
	unsigned int	length = 0;			// size after unpacking in bytes
	unsigned long	crc = 0;
	bool			deflated = false;
	bool			checked = false;	// true = crc is set and the data must match it
};

// don't use the zone, hunk, console or paks on these threads
class BackgroundReads
{
public:
	struct Job;
	using Handle = std::shared_ptr<Job>;

	static Handle start( FilePlace place );

	// nullptr = not ready
	static const byte *result( const Handle &job, bool wait );
	static bool failed( const Handle &job );
};

#endif
