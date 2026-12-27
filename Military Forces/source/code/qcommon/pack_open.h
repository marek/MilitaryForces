#ifndef PACK_OPEN_H
#define PACK_OPEN_H

#include <memory>
#include <string>

#include "unzip.h"

class PackSeal;

// main thread only
class PackOpen
{
public:
	static unzFile open( const char *file, std::string &why );

	// nullptr = plain pak
	static std::shared_ptr<const PackSeal> sealOf( const char *file );
};

#endif
