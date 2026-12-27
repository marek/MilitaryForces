#include "sealed_pack.h"

#include <algorithm>
#include <cstring>
#include <map>

#ifdef USE_SEALED_PACKS
#include <sodium.h>
#endif

namespace {

constexpr char			SEAL_MAGIC[] = "MFSEALED";
constexpr uint32_t		SEAL_VERSION = 2;
constexpr std::string_view	SEAL_PURPOSE = "MilitaryForces sealed pack 1";
constexpr std::string_view	SIGN_PURPOSE = "MilitaryForces signed pack 2";

constexpr size_t	MAGIC_SIZE = sizeof( SEAL_MAGIC ) - 1;
constexpr size_t	VERSION_AT = 8, KEY_AT = 12, BLOCK_AT = 16, LENGTH_AT = 24, SALT_AT = SEAL_ID_AT, TAG_AT = 48, HEADER_SIZE = 64;
constexpr size_t	SALT_SIZE = SEAL_ID_SIZE;
constexpr size_t	TAG_SIZE = 16;
constexpr size_t	SIGNATURE_SIZE = 64;
constexpr size_t	BLOCK_SIZE = 64 * 1024;
constexpr size_t	STRIDE = BLOCK_SIZE + TAG_SIZE;
constexpr size_t	BLOCKS_AT_ONCE = 16;		// a long read is split into pieces of 1 MiB

uint64_t number( const uint8_t *at, size_t bytes )
{
	uint64_t n = 0;
	for ( size_t i = 0; i < bytes; i++ ) {
		n |= static_cast<uint64_t>( at[i] ) << ( 8 * i );
	}
	return n;
}

// 64-bit file positions, long has only 32 bits on Windows
bool seekTo( FILE *f, int64_t at, int from = SEEK_SET )
{
#ifdef _WIN32
	return _fseeki64( f, at, from ) == 0;
#else
	return fseeko( f, at, from ) == 0;
#endif
}

int64_t placeIn( FILE *f )
{
#ifdef _WIN32
	return _ftelli64( f );
#else
	return ftello( f );
#endif
}

std::map<uint32_t, PackKey> keys;

int hexDigit( char c )
{
	return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

bool parseKey( std::string_view digits, PackKey &key )
{
	if ( digits.size() != key.size() * 2 ) {
		return false;
	}
	for ( size_t i = 0; i < key.size(); i++ ) {
		const int high = hexDigit( digits[i * 2] ), low = hexDigit( digits[i * 2 + 1] );
		if ( high < 0 || low < 0 ) {
			return false;
		}
		key[i] = static_cast<uint8_t>( high << 4 | low );
	}
	return true;
}

std::string_view nextWord( std::string_view &line )
{
	constexpr std::string_view blanks = " \t\r";
	line.remove_prefix( std::min( line.find_first_not_of( blanks ), line.size() ) );
	const std::string_view word = line.substr( 0, line.find_first_of( blanks ) );
	line.remove_prefix( word.size() );
	return word;
}

}

void PackKeys::add( uint32_t number, const PackKey &key )
{
	keys[number] = key;
}

const PackKey *PackKeys::find( uint32_t number )
{
	const auto found = keys.find( number );
	return found == keys.end() ? nullptr : &found->second;
}

const PackKey *PackKeys::newest()
{
	return keys.empty() ? nullptr : &keys.rbegin()->second;
}

int PackKeys::parse( std::string_view text )
{
	int added = 0;
	while ( !text.empty() ) {
		std::string_view line = text.substr( 0, text.find( '\n' ) );
		text.remove_prefix( std::min( line.size() + 1, text.size() ) );
		line = line.substr( 0, line.find( '#' ) );

		const std::string_view digits = nextWord( line );
		constexpr size_t MAX_DIGITS = 9;		// any number with this many digits fits in 32 bits
		if ( digits.empty() || digits.size() > MAX_DIGITS || digits.find_first_not_of( "0123456789" ) != digits.npos ) {
			continue;
		}
		uint32_t number = 0;
		for ( char c : digits ) {
			number = number * 10 + ( c - '0' );
		}
		PackKey key;
		if ( parseKey( nextWord( line ), key ) ) {
			add( number, key );
			added++;
		}
	}
	return added;
}

#ifdef USE_SEALED_PACKS

struct PackSeal::Cipher
{
	crypto_aead_aes256gcm_state	context;
	uint8_t						header[TAG_AT];

	Cipher( const PackKey &key, const uint8_t *head )
	{
		std::memcpy( header, head, sizeof( header ) );

		uint8_t secret[crypto_kdf_hkdf_sha256_KEYBYTES], packKey[crypto_aead_aes256gcm_KEYBYTES];
		crypto_kdf_hkdf_sha256_extract( secret, header + SALT_AT, SALT_SIZE, key.data(), key.size() );
		crypto_kdf_hkdf_sha256_expand( packKey, sizeof( packKey ), SEAL_PURPOSE.data(), SEAL_PURPOSE.size(), secret );
		crypto_aead_aes256gcm_beforenm( &context, packKey );
	}

	bool open( const uint8_t *nonce, size_t size, const uint8_t *from, const uint8_t *tag, uint8_t *to ) const
	{
		return crypto_aead_aes256gcm_decrypt_detached_afternm( to, nullptr, from, size, tag, header, TAG_AT, nonce, &context ) == 0;
	}
};

namespace {

bool hasAes()
{
	static const bool has = sodium_init() >= 0 && crypto_aead_aes256gcm_is_available();
	return has;
}

PackHash hashOf( const uint8_t *data, size_t size )
{
	PackHash hash;
	crypto_generichash( hash.data(), hash.size(), data, size, nullptr, 0 );
	return hash;
}

}

#else

struct PackSeal::Cipher {};

#endif

PackKind PackSeal::look( FILE *f, std::shared_ptr<const PackSeal> &seal, uint32_t &keyNumber )
{
	uint8_t head[HEADER_SIZE];

	seal.reset();
	if ( !seekTo( f, 0 ) ) {
		return PackKind::unreadable;
	}
	const size_t got = fread( head, 1, sizeof( head ), f );
	if ( got < MAGIC_SIZE || std::memcmp( head, SEAL_MAGIC, MAGIC_SIZE ) != 0 ) {
		return ferror( f ) ? PackKind::unreadable : PackKind::plain;
	}
	if ( got < sizeof( head ) ) {
		return PackKind::cutOff;
	}
	keyNumber = static_cast<uint32_t>( number( head + KEY_AT, 4 ) );
	if ( number( head + VERSION_AT, 4 ) != SEAL_VERSION || number( head + BLOCK_AT, 4 ) != BLOCK_SIZE ) {
		return PackKind::unknown;
	}
#ifdef USE_SEALED_PACKS
	if ( !hasAes() ) {
		return PackKind::noAes;
	}
	const PackKey *key = PackKeys::find( keyNumber );
	if ( !key ) {
		return PackKind::noKey;
	}

	auto cipher = std::make_shared<Cipher>( *key, head );
	uint8_t nonce[crypto_aead_aes256gcm_NPUBBYTES];
	std::memset( nonce, 255, sizeof( nonce ) );
	if ( !cipher->open( nonce, 0, head, head + TAG_AT, nullptr ) ) {
		return PackKind::wrongKey;
	}

	// the header has been checked, so its length is safe to use
	constexpr int64_t MAX_LENGTH = int64_t{ 1 } << 40;
	const int64_t length = static_cast<int64_t>( number( head + LENGTH_AT, 8 ) );
	if ( length < 0 || length > MAX_LENGTH ) {
		return PackKind::cutOff;
	}
	const int64_t blocks = ( length + static_cast<int64_t>( BLOCK_SIZE ) - 1 ) / static_cast<int64_t>( BLOCK_SIZE );
	const int64_t hashesAt = static_cast<int64_t>( HEADER_SIZE ) + length + blocks * static_cast<int64_t>( TAG_SIZE );
	const size_t hashesSize = static_cast<size_t>( blocks ) * sizeof( PackHash );
	if ( !seekTo( f, 0, SEEK_END ) || placeIn( f ) != hashesAt + static_cast<int64_t>( hashesSize + SIGNATURE_SIZE ) ) {
		return PackKind::cutOff;
	}

	constexpr size_t SIGNED_HASHES_AT = SIGN_PURPOSE.size() + TAG_AT;
	std::vector<uint8_t> message( SIGNED_HASHES_AT + hashesSize );
	uint8_t signature[SIGNATURE_SIZE];
	std::memcpy( message.data(), SIGN_PURPOSE.data(), SIGN_PURPOSE.size() );
	std::memcpy( message.data() + SIGN_PURPOSE.size(), head, TAG_AT );
	if ( !seekTo( f, hashesAt ) || fread( message.data() + SIGNED_HASHES_AT, 1, hashesSize, f ) != hashesSize
		|| fread( signature, 1, sizeof( signature ), f ) != sizeof( signature ) ) {
		return PackKind::unreadable;
	}
	if ( crypto_sign_verify_detached( signature, message.data(), message.size(), key->data() ) != 0 ) {
		return PackKind::notSigned;
	}

	auto made = std::make_shared<PackSeal>();
	made->cipher_ = std::move( cipher );
	made->length_ = length;
	made->hashes_.resize( static_cast<size_t>( blocks ) );
	std::copy_n( message.data() + SIGNED_HASHES_AT, hashesSize, reinterpret_cast<uint8_t *>( made->hashes_.data() ) );
	seal = std::move( made );
	return PackKind::sealed;
#else
	return PackKind::unknown;
#endif
}

SealedFile::SealedFile( FILE *f, std::shared_ptr<const PackSeal> seal ) : file_( f ), seal_( std::move( seal ) )
{
}

SealedFile::~SealedFile()
{
	fclose( file_ );
}

bool SealedFile::open( int64_t block, size_t blocks, uint8_t *to )
{
#ifdef USE_SEALED_PACKS
	const int64_t place = static_cast<int64_t>( HEADER_SIZE ) + block * static_cast<int64_t>( STRIDE );
	const size_t size = static_cast<size_t>( std::min<int64_t>( length() - block * static_cast<int64_t>( BLOCK_SIZE ), blocks * BLOCK_SIZE ) );
	const size_t stored = size + blocks * TAG_SIZE;

	if ( sealed_.size() < stored ) {
		sealed_.resize( stored );
	}
	if ( filePos_ != place && !seekTo( file_, place ) ) {
		filePos_ = -1;
		damaged_ = damaged_ < 0 ? block : damaged_;
		return false;
	}
	const size_t got = fread( sealed_.data(), 1, stored, file_ );
	filePos_ = got == stored ? place + static_cast<int64_t>( stored ) : -1;

	for ( size_t i = 0; i < blocks; i++ ) {
		const uint8_t *from = sealed_.data() + i * STRIDE;
		const size_t bytes = std::min( size - i * BLOCK_SIZE, BLOCK_SIZE );
		uint8_t nonce[crypto_aead_aes256gcm_NPUBBYTES] = {};
		for ( size_t n = 0; n < sizeof( block ); n++ ) {
			nonce[n] = static_cast<uint8_t>( ( block + static_cast<int64_t>( i ) ) >> ( 8 * n ) );
		}
		if ( i * STRIDE + bytes + TAG_SIZE > got
			|| hashOf( from, bytes + TAG_SIZE ) != seal_->hashes_[static_cast<size_t>( block ) + i]
			|| !seal_->cipher_->open( nonce, bytes, from, from + bytes, to + i * BLOCK_SIZE ) ) {
			std::memset( to + i * BLOCK_SIZE, 0, size - i * BLOCK_SIZE );
			damaged_ = damaged_ < 0 ? block + static_cast<int64_t>( i ) : damaged_;
			return false;
		}
	}
	return true;
#else
	return false;
#endif
}

size_t SealedFile::read( int64_t at, void *to, size_t count )
{
	if ( at < 0 || at >= length() ) {
		return 0;
	}
	count = static_cast<size_t>( std::min<int64_t>( count, length() - at ) );

	uint8_t *out = static_cast<uint8_t *>( to );
	size_t done = 0;
	while ( done < count ) {
		const int64_t block = ( at + done ) / BLOCK_SIZE;
		const size_t skip = ( at + done ) % BLOCK_SIZE;
		const size_t whole = ( count - done ) / BLOCK_SIZE;
		if ( skip == 0 && whole > 0 ) {
			const size_t blocks = std::min( whole, BLOCKS_AT_ONCE );
			if ( !open( block, blocks, out + done ) ) {
				break;
			}
			done += blocks * BLOCK_SIZE;
			continue;
		}
		if ( block != heldBlock_ ) {
			held_.resize( BLOCK_SIZE );
			heldBlock_ = -1;
			if ( !open( block, 1, held_.data() ) ) {
				break;
			}
			heldBlock_ = block;
		}
		const size_t part = std::min( count - done, BLOCK_SIZE - skip );
		std::memcpy( out + done, held_.data() + skip, part );
		done += part;
	}
	return done;
}

#ifdef USE_SEALED_PACKS

namespace {

constexpr std::string_view	SAVED_PURPOSE = "MilitaryForces saved file 1";

const crypto_aead_aes256gcm_state &savedCipher()
{
	static const crypto_aead_aes256gcm_state cipher = [] {
		crypto_aead_aes256gcm_state made;
		const PackKey &key = *PackKeys::newest();
		uint8_t secret[crypto_kdf_hkdf_sha256_KEYBYTES], savedKey[crypto_aead_aes256gcm_KEYBYTES];
		crypto_kdf_hkdf_sha256_extract( secret, nullptr, 0, key.data(), key.size() );
		crypto_kdf_hkdf_sha256_expand( savedKey, sizeof( savedKey ), SAVED_PURPOSE.data(), SAVED_PURPOSE.size(), secret );
		crypto_aead_aes256gcm_beforenm( &made, savedKey );
		return made;
	}();
	return cipher;
}

}

bool SavedSeal::ready()
{
	return PackKeys::newest() && hasAes();
}

SavedSeal::Proof SavedSeal::lock( uint8_t *data, size_t size )
{
	Proof proof;
	uint8_t *tag = proof.data() + crypto_aead_aes256gcm_NPUBBYTES;
	randombytes_buf( proof.data(), crypto_aead_aes256gcm_NPUBBYTES );
	crypto_aead_aes256gcm_encrypt_detached_afternm( data, tag, nullptr, data, size, nullptr, 0, nullptr, proof.data(), &savedCipher() );
	return proof;
}

bool SavedSeal::open( uint8_t *data, size_t size, const Proof &proof )
{
	const uint8_t *tag = proof.data() + crypto_aead_aes256gcm_NPUBBYTES;
	return ready() && crypto_aead_aes256gcm_decrypt_detached_afternm( data, nullptr, data, size, tag, nullptr, 0, proof.data(), &savedCipher() ) == 0;
}

#else

bool SavedSeal::ready() { return false; }
SavedSeal::Proof SavedSeal::lock( uint8_t *, size_t ) { return {}; }
bool SavedSeal::open( uint8_t *, size_t, const Proof & ) { return false; }

#endif
