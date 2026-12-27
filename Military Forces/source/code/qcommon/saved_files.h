#ifndef SAVED_FILES_H
#define SAVED_FILES_H

#include "background_reads.h"

#include <cstdint>
#include <memory>

// Files the game makes for itself in the home folder, packed and read on threads.
// Layout: head, savedSize_t, data packed with deflate, encrypted if the build has a key.
class SavedFiles
{
public:
	// returns at once, the file is packed and written on a thread
	static void write( const char *qpath, const void *head, int headSize, std::unique_ptr<byte[]> data, uint32_t length );

	static bool readHead( const char *qpath, void *head, int headSize );

	// length: size of the data after unpacking. nullptr = no such file
	static BackgroundReads::Handle readData( const char *qpath, int headSize, uint32_t length );
};

#endif
