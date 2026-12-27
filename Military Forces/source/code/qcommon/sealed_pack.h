#ifndef SEALED_PACK_H
#define SEALED_PACK_H

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

// signed pk3 encrypted with AES-256-GCM, little endian
//   0  "MFSEALED"
//   8  version (32 bits)
//  12  key number (32 bits)
//  16  block size (32 bits)
//  20  0 (32 bits)
//  24  length of the pk3 (64 bits)
//  32  16 random bytes, the salt
//  48  tag of the header
//  64  blocks of up to 64 KiB, each followed by a 16 byte tag
//      BLAKE2b-256 of every block with its tag
//      Ed25519 signature of SIGN_PURPOSE, the first 48 bytes and the hashes
// One Ed25519 key pair: the private half locks and signs and is not in the game, the game half opens and checks
// key: HKDF-SHA256 of the game half, info "MilitaryForces sealed pack 1"
// nonce: block number (64 bits) + 4 zero bytes, header uses 12 bytes of 255
// AAD: first 48 bytes of the header

using PackKey = std::array<uint8_t, 32>;
using PackHash = std::array<uint8_t, 32>;

inline constexpr size_t SEAL_ID_AT = 32, SEAL_ID_SIZE = 16;

// main thread only
class PackKeys
{
public:
	static void add( uint32_t number, const PackKey &key );
	static const PackKey *find( uint32_t number );

	static const PackKey *newest();

	// one game half per line: <number> <64 hex digits>, # = comment
	static int parse( std::string_view text );

	static void embedded();
};

enum class PackKind
{
	plain,			// not sealed
	sealed,			// sealed, and the key for it is known
	noKey,
	noAes,			// the processor has no AES instructions
	wrongKey,		// wrong key or damaged header
	cutOff,			// the file does not have the size its header says
	unknown,		// other version
	notSigned,		// the signature does not fit
	unreadable
};

// Key and size of one sealed pack. Never changes after it is made, so threads can share it
class PackSeal
{
public:
	static PackKind look( FILE *f, std::shared_ptr<const PackSeal> &seal, uint32_t &number );

	int64_t length() const { return length_; }

private:
	friend class SealedFile;
	struct Cipher;

	std::shared_ptr<const Cipher>	cipher_;
	std::vector<PackHash>			hashes_;
	int64_t							length_ = 0;
};

// reads a sealed pack, use one object per thread
class SealedFile
{
public:
	SealedFile( FILE *f, std::shared_ptr<const PackSeal> seal );
	~SealedFile();
	SealedFile( const SealedFile & ) = delete;
	SealedFile &operator=( const SealedFile & ) = delete;

	int64_t length() const { return seal_->length(); }

	// returns fewer bytes at the end of the pack or at a damaged block
	size_t read( int64_t at, void *to, size_t count );

	int64_t damaged() const { return damaged_; }

private:
	bool open( int64_t block, size_t blocks, uint8_t *to );

	FILE							*file_;
	std::shared_ptr<const PackSeal>	seal_;
	std::vector<uint8_t>			sealed_, held_;		// encrypted blocks from the disk / the last block that was read only in part, decrypted
	int64_t							heldBlock_ = -1;
	int64_t							filePos_ = -1;
	int64_t							damaged_ = -1;
};

// encrypts the files the game saves for itself, thread safe
class SavedSeal
{
public:
	using Proof = std::array<uint8_t, 28>;		// nonce and tag

	static bool ready();		// false = this build has no key, files are saved plain
	static Proof lock( uint8_t *data, size_t size );
	static bool open( uint8_t *data, size_t size, const Proof &proof );
};

#endif
