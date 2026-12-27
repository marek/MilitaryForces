/*
===========================================================================
Copyright (C) 1999-2005 Id Software, Inc.

This file is part of Quake III Arena source code.

Quake III Arena source code is free software; you can redistribute it
and/or modify it under the terms of the GNU General Public License as
published by the Free Software Foundation; either version 2 of the License,
or (at your option) any later version.

Quake III Arena source code is distributed in the hope that it will be
useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with Quake III Arena source code; if not, write to the Free Software
Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA  02110-1301  USA
===========================================================================
*/

// Use EnumProcesses() with Windows XP compatibility
constexpr int PSAPI_VERSION = 1;

#include "../game/q_shared.h"
#include "../qcommon/qcommon.h"
#include "sys_local.h"

#include <windows.h>
#include <lmerr.h>
#include <lmcons.h>
#include <lmwksta.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <direct.h>
#include <io.h>
#include <conio.h>
#include <wincrypt.h>
#include <shlobj.h>
#include <psapi.h>
#include <float.h>

#ifndef KEY_WOW64_32KEY
#define KEY_WOW64_32KEY 0x0200
#endif

#ifndef DEDICATED
static UINT timerResolution = 0;
#endif

/*
================
Sys_SetFPUCW
Set FPU control word to default value
================
*/

#ifndef _RC_CHOP
// mingw doesn't seem to have these defined :(

  constexpr unsigned int _MCW_EM = 0x0008001fU;
  constexpr unsigned int _MCW_RC = 0x00000300U;
  constexpr unsigned int _MCW_PC = 0x00030000U;
  constexpr unsigned int _RC_NEAR = 0x00000000U;
  constexpr unsigned int _PC_53 = 0x00010000U;
  
  unsigned int _controlfp(unsigned int new, unsigned int mask);
#endif

#define FPUCWMASK1 (_MCW_RC | _MCW_EM)
#define FPUCW (_RC_NEAR | _MCW_EM | _PC_53)

#if idx64
#define FPUCWMASK	(FPUCWMASK1)
#else
#define FPUCWMASK	(FPUCWMASK1 | _MCW_PC)
#endif

void Sys_SetFloatEnv(void)
{
	_controlfp(FPUCW, FPUCWMASK);
}

// Windows can block Documents even with full rights, so write a test file
static bool Sys_CanWriteIn( const char *folder )
{
	char path[ MAX_OSPATH ];
	Q_strncpyz( path, folder, sizeof(path) );
	if( char *last = strrchr( path, PATH_SEP ) )
	{
		*last = 0;
		CreateDirectoryA( path, NULL );
	}
	CreateDirectoryA( folder, NULL );

	Com_sprintf( path, sizeof(path), "%s%cwrite.tmp", folder, PATH_SEP );
	const HANDLE file = CreateFileA( path, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, NULL );
	if( file == INVALID_HANDLE_VALUE )
		return false;
	CloseHandle( file );
	return true;
}

// only the player can allow this in Windows
// true = we can write now
static bool Sys_AskForDocuments( const char *folder, const char *instead )
{
#ifdef DEDICATED
	(void)folder; (void)instead;
	return false;
#else
	char declined[ MAX_OSPATH ];
	Com_sprintf( declined, sizeof(declined), "%s%cplay-without-documents.txt", instead, PATH_SEP );
	if( GetFileAttributesA( declined ) != INVALID_FILE_ATTRIBUTES )
		return false;

	char program[ MAX_OSPATH ] = { 0 };
	GetModuleFileNameA( NULL, program, sizeof(program) - 1 );
	char text[ 4 * MAX_OSPATH ];
	Com_sprintf( text, sizeof(text),
		"Windows is stopping Military Forces from saving your settings in\n%s\n\n"
		"To allow it, open Windows Security, choose \"Allow an app through Controlled folder access\" and add\n%s\n\n"
		"Yes: open Windows Security now\n"
		"No: play without it. Your settings are kept in\n%s", folder, program, instead );
	if( MessageBoxA( NULL, text, "Military Forces", MB_YESNO | MB_ICONINFORMATION | MB_SETFOREGROUND ) == IDYES )
	{
		ShellExecuteA( NULL, "open", "windowsdefender://ransomwareprotection", NULL, NULL, SW_SHOWNORMAL );
		while( MessageBoxA( NULL, "Choose Retry when Military Forces has been allowed.\n\nCancel plays without it this time.",
			"Military Forces", MB_RETRYCANCEL | MB_ICONINFORMATION | MB_SETFOREGROUND ) == IDRETRY )
		{
			if( Sys_CanWriteIn( folder ) )
				return true;
		}
		return false;
	}

	CreateDirectoryA( instead, NULL );
	const HANDLE file = CreateFileA( declined, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
	if( file != INVALID_HANDLE_VALUE )
	{
		const char note[] = "Settings are kept here because Windows guards Documents. Delete this file to be asked again.\r\n";
		DWORD written;
		WriteFile( file, note, sizeof(note) - 1, &written, NULL );
		CloseHandle( file );
	}
	return false;
#endif
}

/*
================
Sys_DefaultHomePath
================
*/
static char *Sys_DefaultHomePath( void )
{
	static char homePath[ MAX_OSPATH ] = { 0 };

	if(!*homePath && com_homepath)
	{
		TCHAR szPath[MAX_PATH];
		TCHAR szDocuments[MAX_PATH];

		if( !SUCCEEDED( SHGetFolderPathA( NULL, CSIDL_APPDATA,
						NULL, 0, szPath ) ) )
		{
			Common::printf("Unable to detect CSIDL_APPDATA\n");
			return NULL;
		}

		if(com_homepath->asString()[0])
		{
			Com_sprintf(homePath, sizeof(homePath), "%s%c%s", szPath, PATH_SEP, com_homepath->asString());
			return homePath;
		}

		// use AppData if we can't write to Documents
		char other[ MAX_OSPATH ];
		Com_sprintf(other, sizeof(other), "%s%c%s", szPath, PATH_SEP, HOMEPATH_NAME);
		Q_strncpyz( homePath, other, sizeof(homePath) );

		// player picked a folder
		if( CvarSystem::variableString( "fs_homepath" )[0] )
			return homePath;

		if( SUCCEEDED( SHGetFolderPathA( NULL, CSIDL_PERSONAL, NULL, 0, szDocuments ) ) )
		{
			char documents[ MAX_OSPATH ];
			Com_sprintf(documents, sizeof(documents), "%s%c%s", szDocuments, PATH_SEP, HOMEPATH_NAME_WINDOWS);
			const bool fresh = GetFileAttributesA( documents ) == INVALID_FILE_ATTRIBUTES;
			if( Sys_CanWriteIn( documents ) || Sys_AskForDocuments( documents, other ) )
			{
				// can't move to another drive, keep the old folder
				if( fresh && GetFileAttributesA( other ) != INVALID_FILE_ATTRIBUTES )
				{
					RemoveDirectoryA( documents );
					if( !MoveFileExA( other, documents, 0 ) )
						return homePath;
				}
				Q_strncpyz( homePath, documents, sizeof(homePath) );
			}
			else
				Common::printf( "Windows does not let the game write in %s, settings go to %s\n", documents, other );
		}
	}

	return homePath;
}

char *System::defaultHomeConfigPath(void) { return Sys_DefaultHomePath(); }
char *System::defaultHomeDataPath(void)   { return Sys_DefaultHomePath(); }
char *System::defaultHomeStatePath(void)  { return Sys_DefaultHomePath(); }

/*
================
System::steamPath
================
*/
char *System::steamPath( void )
{
	return "";
}

/*
================
System::gogPath
================
*/
char *System::gogPath( void )
{
	return "";
}

/*
================
System::microsoftStorePath
================
*/
char* System::microsoftStorePath(void)
{
	return "";
}

/*
================
System::milliseconds
================
*/
int sys_timeBase;
int System::milliseconds (void)
{
	int             sys_curtime;
	static bool initialized = false;

	if (!initialized) {
		sys_timeBase = timeGetTime();
		initialized = true;
	}
	sys_curtime = timeGetTime() - sys_timeBase;

	return sys_curtime;
}

/*
================
System::randomBytes
================
*/
bool System::randomBytes( byte *string, int len )
{
	HCRYPTPROV  prov;

	if( !CryptAcquireContext( &prov, NULL, NULL,
		PROV_RSA_FULL, CRYPT_VERIFYCONTEXT ) )  {

		return false;
	}

	if( !CryptGenRandom( prov, len, (BYTE *)string ) )  {
		CryptReleaseContext( prov, 0 );
		return false;
	}
	CryptReleaseContext( prov, 0 );
	return true;
}

/*
================
System::getCurrentUser
================
*/
char *System::getCurrentUser( void )
{
	static char s_userName[1024];
	unsigned long size = sizeof( s_userName );

	if( !GetUserName( s_userName, &size ) )
		strcpy( s_userName, "player" );

	if( !s_userName[0] )
	{
		strcpy( s_userName, "player" );
	}

	return s_userName;
}

#define MEM_THRESHOLD 96*1024*1024

/*
==================
System::lowPhysicalMemory
==================
*/
bool System::lowPhysicalMemory( void )
{
	MEMORYSTATUS stat;
	GlobalMemoryStatus (&stat);
	return (stat.dwTotalPhys <= MEM_THRESHOLD) ? true : false;
}

/*
==============
System::baseName
==============
*/
const char *System::baseName( char *path )
{
	static char base[ MAX_OSPATH ] = { 0 };
	int length;

	length = strlen( path ) - 1;

	// Skip trailing slashes
	while( length > 0 && path[ length ] == '\\' )
		length--;

	while( length > 0 && path[ length - 1 ] != '\\' )
		length--;

	Q_strncpyz( base, &path[ length ], sizeof( base ) );

	length = strlen( base ) - 1;

	// Strip trailing slashes
	while( length > 0 && base[ length ] == '\\' )
    base[ length-- ] = '\0';

	return base;
}

/*
==============
System::dirName
==============
*/
const char *System::dirName( char *path )
{
	static char dir[ MAX_OSPATH ] = { 0 };
	int length;

	Q_strncpyz( dir, path, sizeof( dir ) );
	length = strlen( dir ) - 1;

	while( length > 0 && dir[ length ] != '\\' )
		length--;

	dir[ length ] = '\0';

	return dir;
}

/*
==============
System::fileOpen
==============
*/
FILE *System::fileOpen( const char *ospath, const char *mode ) {
	size_t length;

	// Windows API ignores all trailing spaces and periods which can get around Quake 3 file system restrictions.
	length = strlen( ospath );
	if ( length == 0 || ospath[length-1] == ' ' || ospath[length-1] == '.' ) {
		return NULL;
	}

	return fopen( ospath, mode );
}

/*
==============
System::makeDir
==============
*/
bool System::makeDir( const char *path )
{
	if( !CreateDirectory( path, NULL ) )
	{
		if( GetLastError( ) != ERROR_ALREADY_EXISTS )
			return false;
	}

	return true;
}

/*
==================
System::makeFifo
Noop on windows because named pipes do not function the same way
==================
*/
FILE *System::makeFifo( const char *ospath )
{
	return NULL;
}

/*
==============
System::cwd
==============
*/
char *System::cwd( void ) {
	static char cwd[MAX_OSPATH];

	_getcwd( cwd, sizeof( cwd ) - 1 );
	cwd[MAX_OSPATH-1] = 0;

	return cwd;
}

/*
==============
Sys_BinaryPathRelative
==============
*/
char *Sys_BinaryPathRelative(const char *relative)
{
	static char resolved[MAX_OSPATH];
	char combined[MAX_OSPATH];

	snprintf(combined, sizeof(combined), "%s\\%s", Sys_BinaryPath(), relative);

	DWORD len = GetFullPathNameA(combined, MAX_OSPATH, resolved, NULL);
	if (len == 0 || len >= MAX_OSPATH)
		return NULL;

	return resolved;
}

/*
==============================================================

DIRECTORY SCANNING

==============================================================
*/

#define MAX_FOUND_FILES 0x1000

/*
==============
Sys_ListFilteredFiles
==============
*/
void Sys_ListFilteredFiles( const char *basedir, char *subdirs, char *filter, char **list, int *numfiles )
{
	char		search[MAX_OSPATH], newsubdirs[MAX_OSPATH];
	char		filename[MAX_OSPATH];
	intptr_t	findhandle;
	struct _finddata_t findinfo;

	if ( *numfiles >= MAX_FOUND_FILES - 1 ) {
		return;
	}

	if ( basedir[0] == '\0' ) {
		return;
	}

	if (strlen(subdirs)) {
		Com_sprintf( search, sizeof(search), "%s\\%s\\*", basedir, subdirs );
	}
	else {
		Com_sprintf( search, sizeof(search), "%s\\*", basedir );
	}

	findhandle = _findfirst (search, &findinfo);
	if (findhandle == -1) {
		return;
	}

	do {
		if (findinfo.attrib & _A_SUBDIR) {
			if (Q_stricmp(findinfo.name, ".") && Q_stricmp(findinfo.name, "..")) {
				if (strlen(subdirs)) {
					Com_sprintf( newsubdirs, sizeof(newsubdirs), "%s\\%s", subdirs, findinfo.name);
				}
				else {
					Com_sprintf( newsubdirs, sizeof(newsubdirs), "%s", findinfo.name);
				}
				Sys_ListFilteredFiles( basedir, newsubdirs, filter, list, numfiles );
			}
		}
		if ( *numfiles >= MAX_FOUND_FILES - 1 ) {
			break;
		}
		Com_sprintf( filename, sizeof(filename), "%s\\%s", subdirs, findinfo.name );
		if (!Common::filterPath( filter, filename, false ))
			continue;
		list[ *numfiles ] = CopyString( filename );
		(*numfiles)++;
	} while ( _findnext (findhandle, &findinfo) != -1 );

	_findclose (findhandle);
}

/*
==============
strgtr
==============
*/
static bool strgtr(const char *s0, const char *s1)
{
	int l0, l1, i;

	l0 = strlen(s0);
	l1 = strlen(s1);

	if (l1<l0) {
		l0 = l1;
	}

	for(i=0;i<l0;i++) {
		if (s1[i] > s0[i]) {
			return true;
		}
		if (s1[i] < s0[i]) {
			return false;
		}
	}
	return false;
}

/*
==============
System::listFiles
==============
*/
char **System::listFiles( const char *directory, const char *extension, char *filter, int *numfiles, bool wantsubs )
{
	char		search[MAX_OSPATH];
	int			nfiles;
	char		**listCopy;
	char		*list[MAX_FOUND_FILES];
	struct _finddata_t findinfo;
	intptr_t		findhandle;
	int			flag;
	int			i;
	int			extLen;

	if (filter) {

		nfiles = 0;
		Sys_ListFilteredFiles( directory, "", filter, list, &nfiles );

		list[ nfiles ] = 0;
		*numfiles = nfiles;

		if (!nfiles)
			return NULL;

		listCopy = Zone::malloc( ( nfiles + 1 ) * sizeof( *listCopy ) );
		for ( i = 0 ; i < nfiles ; i++ ) {
			listCopy[i] = list[i];
		}
		listCopy[i] = NULL;

		return listCopy;
	}

	if ( directory[0] == '\0' ) {
		*numfiles = 0;
		return NULL;
	}

	if ( !extension) {
		extension = "";
	}

	// passing a slash as extension will find directories
	if ( extension[0] == '/' && extension[1] == 0 ) {
		extension = "";
		flag = 0;
	} else {
		flag = _A_SUBDIR;
	}

	extLen = strlen( extension );

	Com_sprintf( search, sizeof(search), "%s\\*%s", directory, extension );

	// search
	nfiles = 0;

	findhandle = _findfirst (search, &findinfo);
	if (findhandle == -1) {
		*numfiles = 0;
		return NULL;
	}

	do {
		if ( (!wantsubs && flag ^ ( findinfo.attrib & _A_SUBDIR )) || (wantsubs && findinfo.attrib & _A_SUBDIR) ) {
			if (*extension) {
				if ( strlen( findinfo.name ) < extLen ||
					Q_stricmp(
						findinfo.name + strlen( findinfo.name ) - extLen,
						extension ) ) {
					continue; // didn't match
				}
			}
			if ( nfiles == MAX_FOUND_FILES - 1 ) {
				break;
			}
			list[ nfiles ] = CopyString( findinfo.name );
			nfiles++;
		}
	} while ( _findnext (findhandle, &findinfo) != -1 );

	list[ nfiles ] = 0;

	_findclose (findhandle);

	// return a copy of the list
	*numfiles = nfiles;

	if ( !nfiles ) {
		return NULL;
	}

	listCopy = Zone::malloc( ( nfiles + 1 ) * sizeof( *listCopy ) );
	for ( i = 0 ; i < nfiles ; i++ ) {
		listCopy[i] = list[i];
	}
	listCopy[i] = NULL;

	do {
		flag = 0;
		for(i=1; i<nfiles; i++) {
			if (strgtr(listCopy[i-1], listCopy[i])) {
				char *temp = listCopy[i];
				listCopy[i] = listCopy[i-1];
				listCopy[i-1] = temp;
				flag = 1;
			}
		}
	} while(flag);

	return listCopy;
}

/*
==============
System::freeFileList
==============
*/
void System::freeFileList( char **list )
{
	int i;

	if ( !list ) {
		return;
	}

	for ( i = 0 ; list[i] ; i++ ) {
		Zone::free( list[i] );
	}

	Zone::free( list );
}


/*
==============
System::sleepMsec

Block execution for msec or until input is received.
==============
*/
void System::sleepMsec( int msec )
{
	if( msec == 0 )
		return;

#ifdef DEDICATED
	if( msec < 0 )
		WaitForSingleObject( GetStdHandle( STD_INPUT_HANDLE ), INFINITE );
	else
		WaitForSingleObject( GetStdHandle( STD_INPUT_HANDLE ), msec );
#else
	// Client System::sleepMsec doesn't support waiting on stdin
	if( msec < 0 )
		return;

	Sleep( msec );
#endif
}

/*
==============
Sys_ErrorDialog

Display an error message. Servers only print it, no one may be there to close a window
==============
*/
void Sys_ErrorDialog( const char *error )
{
	System::print( va( "%s\n", error ) );

#ifndef DEDICATED
	if( System::dialog( DT_YES_NO, va( "%s. Copy console log to clipboard?", error ),
			"Error" ) == DR_YES )
	{
		HGLOBAL memoryHandle;
		char *clipMemory;

		memoryHandle = GlobalAlloc( GMEM_MOVEABLE|GMEM_DDESHARE, CON_LogSize( ) + 1 );
		clipMemory = (char *)GlobalLock( memoryHandle );

		if( clipMemory )
		{
			char *p = clipMemory;
			char buffer[ 1024 ];
			unsigned int size;

			while( ( size = CON_LogRead( buffer, sizeof( buffer ) ) ) > 0 )
			{
				Com_Memcpy( p, buffer, size );
				p += size;
			}

			*p = '\0';

			if( OpenClipboard( NULL ) && EmptyClipboard( ) )
				SetClipboardData( CF_TEXT, memoryHandle );

			GlobalUnlock( clipMemory );
			CloseClipboard( );
		}
	}
#endif
}

/*
==============
System::dialog

Display a win32 dialog box
==============
*/
dialogResult_t System::dialog( dialogType_t type, const char *message, const char *title )
{
	UINT uType;

	switch( type )
	{
		default:
		case DT_INFO:      uType = MB_ICONINFORMATION|MB_OK; break;
		case DT_WARNING:   uType = MB_ICONWARNING|MB_OK; break;
		case DT_ERROR:     uType = MB_ICONERROR|MB_OK; break;
		case DT_YES_NO:    uType = MB_ICONQUESTION|MB_YESNO; break;
		case DT_OK_CANCEL: uType = MB_ICONWARNING|MB_OKCANCEL; break;
	}

	switch( MessageBox( NULL, message, title, uType ) )
	{
		default:
		case IDOK:      return DR_OK;
		case IDCANCEL:  return DR_CANCEL;
		case IDYES:     return DR_YES;
		case IDNO:      return DR_NO;
	}
}

/*
==============
Sys_GLimpSafeInit

Windows specific "safe" GL implementation initialisation
==============
*/
void Sys_GLimpSafeInit( void )
{
}

/*
==============
Sys_GLimpInit

Windows specific GL implementation initialisation
==============
*/
void Sys_GLimpInit( void )
{
}

/*
==============
Sys_PlatformInit

Windows specific initialisation
==============
*/
void Sys_PlatformInit( void )
{
#ifndef DEDICATED
	TIMECAPS ptc;
#endif

	Sys_SetFloatEnv();

#ifndef DEDICATED
	if(timeGetDevCaps(&ptc, sizeof(ptc)) == MMSYSERR_NOERROR)
	{
		timerResolution = ptc.wPeriodMin;

		if(timerResolution > 1)
		{
			Common::printf("Warning: Minimum supported timer resolution is %ums "
				"on this system, recommended resolution 1ms\n", timerResolution);
		}
		
		timeBeginPeriod(timerResolution);				
	}
	else
		timerResolution = 0;
#endif
}

/*
==============
Sys_PlatformExit

Windows specific initialisation
==============
*/
void Sys_PlatformExit( void )
{
#ifndef DEDICATED
	if(timerResolution)
		timeEndPeriod(timerResolution);
#endif
}

/*
==============
System::setEnv

set/unset environment variables (empty value removes it)
==============
*/
void System::setEnv(const char *name, const char *value)
{
	if(value)
		_putenv(va("%s=%s", name, value));
	else
		_putenv(va("%s=", name));
}

/*
==============
Sys_PID
==============
*/
int Sys_PID( void )
{
	return GetCurrentProcessId( );
}

/*
==============
Sys_PIDIsRunning
==============
*/
bool Sys_PIDIsRunning( int pid )
{
	DWORD processes[ 1024 ];
	DWORD numBytes, numProcesses;
	int i;

	if( !EnumProcesses( processes, sizeof( processes ), &numBytes ) )
		return false; // Assume it's not running

	numProcesses = numBytes / sizeof( DWORD );

	// Search for the pid
	for( i = 0; i < numProcesses; i++ )
	{
		if( (int)processes[ i ] == pid )
			return true;
	}

	return false;
}

/*
=================
System::dllExtension

Check if filename should be allowed to be loaded as a DLL.
=================
*/
bool System::dllExtension( const char *name ) {
	return COM_CompareExtension( name, DLL_EXT );
}

/*
==============
Sys_OpenFolderInPlatformFileManager
==============
*/
bool Sys_OpenFolderInPlatformFileManager( const char *path )
{
	return ShellExecute( NULL, "explore", path, NULL, NULL, SW_SHOWDEFAULT ) > (HINSTANCE)32;
}

/*
=================
Sys_SetMaxFileLimit
=================
*/
bool Sys_SetMaxFileLimit( void )
{
	return true;
}
