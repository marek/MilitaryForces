#ifndef FILE_SYSTEM_H
#define FILE_SYSTEM_H

#include "background_reads.h"

class FileSystem
{
public:
	static bool initialized( );
	static void initFilesystem ( );
	static void shutdown( bool closemfp );
	static void conditionalRestart(int checksumFeed);
	static void restart( int checksumFeed );
	static char **listFiles( const char *directory, const char *extension, int *numfiles );
	static void freeFileList( char **list );
	static bool fileExists_HomeData( const char *file );
	static bool createPath (const char *OSPath);
	static char *baseDir_BuildOSPath( const char *base, const char *qpath );
	static char *buildOSPath( const char *base, const char *game, const char *qpath );
	static bool compareZipChecksum(const char *zipfile);
	static int loadStack( );
	static int getFileList( const char *path, const char *extension, char *listbuf, int bufsize );
	static fileHandle_t fOpenFileWrite_HomeConfig( const char *filename );
	static fileHandle_t fOpenFileWrite_HomeData( const char *filename );
	static fileHandle_t fOpenFileWrite_HomeState( const char *filename );
	static fileHandle_t fOpenFileAppend_HomeData( const char *filename );
	static fileHandle_t fCreateOpenPipeFile( const char *filename );
	static fileHandle_t baseDir_FOpenFileWrite_HomeConfig( const char *filename );
	static fileHandle_t baseDir_FOpenFileWrite_HomeData( const char *filename );
	static fileHandle_t baseDir_FOpenFileWrite_HomeState( const char *filename );
	static long baseDir_FOpenFileRead( const char *filename, fileHandle_t *fp );
	static void baseDir_Rename_HomeData( const char *from, const char *to, bool safe );
	static long fOpenFileRead( const char *qpath, fileHandle_t *file, bool uniqueFILE );
	static int fileIsInPAK(const char *filename, int *pChecksum );
	static int write( const void *buffer, int len, fileHandle_t f );
	static int read( void *buffer, int len, fileHandle_t f );
	static void fCloseFile( fileHandle_t f );
	static long readFileDir(const char *qpath, void *searchPath, bool unpure, void **buffer);
	static long readFile(const char *qpath, void **buffer);
	// head is read now, the rest later
	static BackgroundReads::Handle readLater( const char *qpath, void *head, int headSize, long *len );
	// Tells whether a file has changed, without reading it. key: the checksum the pk3 holds, or the time of a file outside the paks
	static bool fileKey( const char *qpath, uint32_t *length, uint32_t *key );
	static void forceFlush( fileHandle_t f );
	static void freeFile( void *buffer );
	static void writeFile( const char *qpath, const void *buffer, int size );
	static long filelength(fileHandle_t f);
	static int fTell( fileHandle_t f );
	static void flush( fileHandle_t f );
	static void QDECL printf( fileHandle_t f, const char *fmt, ... ) Q_PRINTF_FUNC(2, 3);
	static int fOpenFileByMode( const char *qpath, fileHandle_t *f, fsMode_t mode );
	static int seek( fileHandle_t f, long offset, int origin );
	static bool filenameCompare( const char *s1, const char *s2 );
	static const char *loadedPakNames( );
	static const char *loadedPakChecksums( );
	static const char *loadedPakPureChecksums( );
	static const char *referencedPakNames( );
	static const char *referencedPakChecksums( );
	static const char *referencedPakPureChecksums( );
	static void clearPakReferences( int flags );
	static void pureServerSetReferencedPaks( const char *pakSums, const char *pakNames );
	static void pureServerSetLoadedPaks( const char *pakSums, const char *pakNames );
	static bool checkDirTraversal(const char *checkdir);
	static bool idPak(char *pak, char *base, int numPaks);
	static bool comparePaks( char *neededpaks, int len, bool dlstring );
	static void remove( const char *osPath );
	static void remove_HomeData( const char *homePath );
	static void filenameCompletion( const char *dir, const char *ext, char *filter, bool stripExt, void(*callback)(const char *s), bool allowNonPureFilesOnDisk );
	static bool which(const char *filename, void *searchPath);

public:
	static long hashFileName( const char *fname, int hashSize );
	static fileHandle_t handleForFile();
	static FILE * fileForHandle( fileHandle_t f );
	static void replaceSeparators( char *path );
	static void checkFilenameIsMutable( const char *filename, const char *function );
	static bool baseDir_FileExists_HomeData( const char *file );
	static fileHandle_t oSPath_FOpenFileWrite( const char *ospath, const char *filename );
	static int returnPath( const char *zname, char *zpath, int *depth );
	static int QDECL paksort( const void *a, const void *b );
	static void addGameDirectory( const char *path );
	static void addGameDirectories( );
	static void reorderPurePaks();
	static void addPathVar( cvar_t *pathVar );
	static void initPathVars();
	static void startup( );

private:
	static int fs_numServerReferencedPaks;
	static bool fs_reordered;
	static cvar_t *fs_pathVars[16];
	static int fs_packFiles;
	static int fs_loadStack;
	static int fs_loadCount;
	static int fs_readCount;
	static cvar_t *fs_basepath;
	static cvar_t *fs_microsoftstorepath;
	static cvar_t *fs_gogpath;
	static cvar_t *fs_steampath;
	static cvar_t *fs_apppath;
	static cvar_t *fs_homestatepath;
	static cvar_t *fs_homedatapath;
	static cvar_t *fs_homeconfigpath;
};

// an open file, closed when the object goes out of scope
class OpenFile
{
public:
	OpenFile( const char *qpath, fsMode_t mode ) { length_ = FileSystem::fOpenFileByMode( qpath, &handle_, mode ); }
	~OpenFile() { if( handle_ ) FileSystem::fCloseFile( handle_ ); }
	OpenFile( const OpenFile& ) = delete;
	OpenFile& operator=( const OpenFile& ) = delete;

	explicit operator bool() const { return length_ >= 0 && handle_ != 0; }
	fileHandle_t handle() const { return handle_; }
	int length() const { return length_; }

private:
	fileHandle_t	handle_ = 0;
	int				length_ = -1;
};

// a whole file read into memory; the buffer is given back when the object goes out of scope
class FileData
{
public:
	explicit FileData( const char *qpath ) { length_ = FileSystem::readFile( qpath, &data_ ); }
	~FileData() { if( data_ ) FileSystem::freeFile( data_ ); }
	FileData( const FileData& ) = delete;
	FileData& operator=( const FileData& ) = delete;

	explicit operator bool() const { return data_ != nullptr; }
	long length() const { return length_; }
	void *data() const { return data_; }
	template<typename T> T *as() const { return static_cast<T *>( data_ ); }

private:
	void	*data_ = nullptr;
	long	length_ = 0;
};

#endif
