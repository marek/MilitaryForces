#include "ui_local.h"
#include "ui_backdrop.h"
#include "../qcommon/file_system.h"
#include "../qcommon/json.h"

namespace
{
	std::map<std::string, Backdrop::shape_t> shapes;

	std::vector<byte> fromBase64( std::string_view text )
	{
		std::vector<byte> out;
		out.reserve( text.size() / 4 * 3 );
		unsigned int bits = 0;
		int count = 0;
		for( const char ch : text )
		{
			int v;
			if( ch >= 'A' && ch <= 'Z' ) v = ch - 'A';
			else if( ch >= 'a' && ch <= 'z' ) v = ch - 'a' + 26;
			else if( ch >= '0' && ch <= '9' ) v = ch - '0' + 52;
			else if( ch == '+' ) v = 62;
			else if( ch == '/' ) v = 63;
			else continue;
			bits = bits << 6 | v;
			count += 6;
			if( count >= 8 )
			{
				count -= 8;
				out.push_back( static_cast<byte>( bits >> count & 0xff ) );
			}
		}
		return out;
	}

	template<typename T> std::vector<T> numbersFrom( std::string_view text )
	{
		const std::vector<byte> bytes = fromBase64( text );
		std::vector<T> out( bytes.size() / sizeof( T ) );
		memcpy( out.data(), bytes.data(), out.size() * sizeof( T ) );
		return out;
	}
}

namespace Backdrop
{
	Json Json::operator[]( const char *name ) const
	{
		const char *value = isObject() ? JSON_ObjectGetNamedValue( at_, end_, name ) : nullptr;
		return value ? Json( value, end_ ) : Json();
	}

	std::vector<Json> Json::list() const
	{
		std::vector<Json> out;
		if( at_ && JSON_ValueGetType( at_, end_ ) == JSONTYPE_ARRAY )
		{
			for( const char *v = JSON_ArrayGetFirstValue( at_, end_ ); v; v = JSON_ArrayGetNextValue( v, end_ ) )
				out.emplace_back( v, end_ );
		}
		return out;
	}

	std::vector<std::pair<std::string, Json>> Json::members() const
	{
		std::vector<std::pair<std::string, Json>> out;
		if( !isObject() )
			return out;
		const char *name = at_ + 1;
		while( name < end_ && *name != '"' && *name != '}' )
			name++;
		while( name && name < end_ && *name == '"' )
		{
			const char *value = JSON_ArrayGetNextValue( name, end_ );
			if( !value )
				break;
			out.emplace_back( std::string( Json( name, end_ ).text() ), Json( value, end_ ) );
			name = JSON_ArrayGetNextValue( value, end_ );
		}
		return out;
	}

	double Json::number( double otherwise ) const { return at_ ? JSON_ValueGetDouble( at_, end_ ) : otherwise; }
	bool Json::truth( bool otherwise ) const { return at_ ? *at_ == 't' : otherwise; }
	bool Json::isObject() const { return at_ && JSON_ValueGetType( at_, end_ ) == JSONTYPE_OBJECT; }
	bool Json::isString() const { return at_ && *at_ == '"'; }

	std::string_view Json::text() const
	{
		if( !isString() )
			return {};
		const char *last = static_cast<const char *>( memchr( at_ + 1, '"', end_ - at_ - 1 ) );
		return last ? std::string_view( at_ + 1, last - at_ - 1 ) : std::string_view();
	}

	bool loadShapes()
	{
		if( !shapes.empty() )
			return true;
		const FileData file( "menu/backdrop/models.json" );
		if( !file )
			return false;
		const char *text = static_cast<const char *>( file.data() );
		const Json all( text, text + file.length() );

		std::map<std::string, int> skins;
		for( const auto &[name, data] : all["skins"].members() )
		{
			const std::vector<byte> jpeg = fromBase64( data.text() );
			skins[name] = refExport.backdrop.Skin( jpeg.data(), static_cast<int>( jpeg.size() ) );
		}
		for( const auto &[name, data] : all["shapes"].members() )
		{
			shape_t &shape = shapes[name];
			shape.points = numbersFrom<float>( data["v"].text() );
			shape.pivot = data["pivot"].numbers<3>();
			shape.size = data["size"].numbers<3>();
			shape.muzzle = data["muzzle"].numbers<3>();
			const std::vector<uint16_t> indexes = numbersFrom<uint16_t>( data["i"].text() );
			const std::vector<float> texCoords = numbersFrom<float>( data["uv"].text() );
			std::vector<backdropSurface_t> surfaces;
			if( !texCoords.empty() )
			{
				for( const Json &skin : data["skins"].list() )
				{
					const std::vector<Json> pair = skin.list();
					if( pair.size() == 2 )
						surfaces.push_back( { skins[std::string( pair[0].text() )], static_cast<int>( pair[1].number() ) } );
				}
			}
			const backdropModel_t model = { shape.points.data(), texCoords.empty() ? nullptr : texCoords.data(), static_cast<int>( shape.points.size() / 6 ),
				indexes.data(), static_cast<int>( indexes.size() ), surfaces.data(), static_cast<int>( surfaces.size() ) };
			shape.number = refExport.backdrop.Model( &model );
		}
		return !shapes.empty();
	}

	void forgetShapes() { shapes.clear(); }

	const shape_t *shapeOf( const std::string &name )
	{
		const auto found = shapes.find( name );
		return found == shapes.end() ? nullptr : &found->second;
	}
}
