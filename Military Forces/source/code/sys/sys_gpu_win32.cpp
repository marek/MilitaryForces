// OpenGL can't pick a graphics card, so we change what opengl32.dll sees

#include "../game/q_shared.h"
#include "../qcommon/qcommon.h"
#include "sys_local.h"

#include <windows.h>
#include <dxgi.h>

#include <algorithm>
#include <string>
#include <vector>

// read by the drivers, 1 = use the fast card
extern "C"
{
__declspec(dllexport) volatile DWORD NvOptimusEnablement = 1;
__declspec(dllexport) volatile int AmdPowerXpressRequestHighPerformance = 1;
}

namespace {

struct GraphicsCard
{
	std::string	name;
	LUID		id;
};

// from d3dkmthk.h, some compilers don't have it
struct OpenAdapterFromHdc
{
	HDC		hdc;
	UINT	adapter;
	LUID	id;
	UINT	source;
};

struct OpenAdapterFromLuid
{
	LUID	id;
	UINT	adapter;
};

using FromHdc_t = LONG ( WINAPI * )( OpenAdapterFromHdc * );
using FromLuid_t = LONG ( WINAPI * )( OpenAdapterFromLuid * );
using CreateFactory_t = HRESULT ( WINAPI * )( REFIID, void ** );

constexpr LONG STATUS_OK = 0;
constexpr const char *CARD_OF_WINDOW = "D3DKMTOpenAdapterFromHdc";

FromHdc_t	fromHdc;
FromLuid_t	fromLuid;
LUID		chosenCard;
bool		cardChosen;

LONG WINAPI chosenAdapter( OpenAdapterFromHdc *asked )
{
	const LONG own = fromHdc( asked );
	if( !cardChosen )
		return own;

	OpenAdapterFromLuid chosen = { chosenCard, 0 };
	if( fromLuid( &chosen ) != STATUS_OK )
		return own;

	asked->adapter = chosen.adapter;
	asked->id = chosenCard;
	return STATUS_OK;
}

void **importOf( HMODULE module, const char *function )
{
	BYTE *base = reinterpret_cast<BYTE *>( module );
	const auto *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>( base );
	const auto *nt = reinterpret_cast<const IMAGE_NT_HEADERS *>( base + dos->e_lfanew );
	const IMAGE_DATA_DIRECTORY &imports = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
	if( !imports.VirtualAddress )
		return nullptr;

	for( auto *dll = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR *>( base + imports.VirtualAddress ); dll->Name; dll++ )
	{
		if( !dll->OriginalFirstThunk )
			continue;
		auto *name = reinterpret_cast<const IMAGE_THUNK_DATA *>( base + dll->OriginalFirstThunk );
		auto *address = reinterpret_cast<IMAGE_THUNK_DATA *>( base + dll->FirstThunk );
		for( ; name->u1.AddressOfData; name++, address++ )
		{
			if( IMAGE_SNAP_BY_ORDINAL( name->u1.Ordinal ) )
				continue;
			const auto *import = reinterpret_cast<const IMAGE_IMPORT_BY_NAME *>( base + name->u1.AddressOfData );
			if( !strcmp( reinterpret_cast<const char *>( import->Name ), function ) )
				return reinterpret_cast<void **>( &address->u1.Function );
		}
	}
	return nullptr;
}

bool answerForOpenGL()
{
	static HMODULE openGL;		// don't free, we changed it
	if( openGL )
		return true;

	const HMODULE gdi = GetModuleHandleA( "gdi32.dll" );
	if( !gdi )
		return false;
	fromHdc = reinterpret_cast<FromHdc_t>( reinterpret_cast<void *>( GetProcAddress( gdi, CARD_OF_WINDOW ) ) );
	fromLuid = reinterpret_cast<FromLuid_t>( reinterpret_cast<void *>( GetProcAddress( gdi, "D3DKMTOpenAdapterFromLuid" ) ) );
	const HMODULE library = LoadLibraryExA( "opengl32.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32 );
	void **asks = library && fromHdc && fromLuid ? importOf( library, CARD_OF_WINDOW ) : nullptr;
	DWORD before;
	if( !asks || !VirtualProtect( asks, sizeof( *asks ), PAGE_READWRITE, &before ) )
	{
		if( library )
			FreeLibrary( library );
		return false;
	}
	*asks = reinterpret_cast<void *>( &chosenAdapter );
	VirtualProtect( asks, sizeof( *asks ), before, &before );
	openGL = library;
	return true;
}

std::vector<GraphicsCard> graphicsCards()
{
	std::vector<GraphicsCard> cards;
	const HMODULE dxgi = LoadLibraryExA( "dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32 );
	const auto create = dxgi ? reinterpret_cast<CreateFactory_t>( reinterpret_cast<void *>( GetProcAddress( dxgi, "CreateDXGIFactory1" ) ) ) : nullptr;
	IDXGIFactory1 *factory;
	if( !create || FAILED( create( __uuidof( IDXGIFactory1 ), reinterpret_cast<void **>( &factory ) ) ) )
		return cards;

	IDXGIAdapter1 *adapter;
	for( UINT i = 0; factory->EnumAdapters1( i, &adapter ) == S_OK; i++ )
	{
		DXGI_ADAPTER_DESC1 about;
		char name[128];
		if( SUCCEEDED( adapter->GetDesc1( &about ) ) && !( about.Flags & DXGI_ADAPTER_FLAG_SOFTWARE ) &&
			WideCharToMultiByte( CP_UTF8, 0, about.Description, -1, name, sizeof( name ), nullptr, nullptr ) )
		{
			// remote desktop lists a card twice
			if( std::ranges::none_of( cards, [&]( const GraphicsCard &c ) { return c.name == name; } ) )
				cards.push_back( { name, about.AdapterLuid } );
		}
		adapter->Release();
	}
	factory->Release();
	return cards;
}

}

void Sys_GraphicsCards( char *names, int size )
{
	names[0] = 0;
	for( const GraphicsCard &card : graphicsCards() )
	{
		Q_strcat( names, size, card.name.c_str() );
		Q_strcat( names, size, "\n" );
	}
}

// works on the next window
bool Sys_ChooseGraphicsCard( const char *name )
{
	cardChosen = false;
	NvOptimusEnablement = 1;
	AmdPowerXpressRequestHighPerformance = 1;
	if( !name[0] )
		return true;

	for( const GraphicsCard &card : graphicsCards() )
	{
		if( Q_stricmp( card.name.c_str(), name ) || !answerForOpenGL() )
			continue;
		chosenCard = card.id;
		cardChosen = true;
		NvOptimusEnablement = 0;
		AmdPowerXpressRequestHighPerformance = 0;
		return true;
	}
	return false;
}
