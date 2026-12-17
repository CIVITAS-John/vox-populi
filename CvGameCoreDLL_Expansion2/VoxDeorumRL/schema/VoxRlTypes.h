// Installed from simulator/schema/shared/VoxRlTypes.h. Edit that source, then reinstall.

#ifndef VOX_RL_TYPES_H
#define VOX_RL_TYPES_H

// Vox Deorum: PCH-less DLL sources must match the game's unchecked STL ABI.
#if defined(CVGAMECOREDLL_EXPORTS)
#if !defined(_SECURE_SCL)
#define _SECURE_SCL 0
#endif
#if !defined(_HAS_ITERATOR_DEBUGGING)
#define _HAS_ITERATOR_DEBUGGING 0
#endif
#endif

#include <stddef.h>
#include <limits>

typedef signed char i8;
typedef unsigned char u8;
typedef signed short i16;
typedef unsigned short u16;
typedef signed int i32;
typedef unsigned int u32;
typedef float f32;

// Capture stores native float defines as IEEE 754 binary32 without numeric conversion.
typedef char VoxRlAssertF32[(sizeof(f32) == 4 && std::numeric_limits<f32>::is_iec559 &&
    std::numeric_limits<f32>::digits == 24 && std::numeric_limits<f32>::max_exponent == 128) ? 1 : -1];

enum { kVoxRlAlignment = 4 };
// Distinguishes a converted unit without directive data from native NONE (-1).
enum { kVoxRlUnknownGreatPeopleDirective = -2 };

// Returns whether adding two serialized lengths fits in a u32 result.
inline bool VoxRlAddU32(u32 left, u32 right, u32& result)
{
    const u32 maximum = ~static_cast<u32>(0);
    if (right > maximum - left)
    {
        return false;
    }
    result = left + right;
    return true;
}

// Returns whether multiplying two serialized lengths fits in a u32 result.
inline bool VoxRlMultiplyU32(u32 left, u32 right, u32& result)
{
    const u32 maximum = ~static_cast<u32>(0);
    if (left != 0 && right > maximum / left)
    {
        return false;
    }
    result = left * right;
    return true;
}

// Rounds a serialized offset up to the portable record alignment.
inline bool VoxRlAlignU32(u32 value, u32& result)
{
    u32 padded = 0;
    if (!VoxRlAddU32(value, kVoxRlAlignment - 1, padded))
    {
        return false;
    }
    result = padded & ~(static_cast<u32>(kVoxRlAlignment) - 1U);
    return true;
}

// Compares two byte sequences without relying on a platform library routine.
inline bool VoxRlBytesEqual(const void* left, const void* right, u32 length)
{
    const u8* leftBytes = static_cast<const u8*>(left);
    const u8* rightBytes = static_cast<const u8*>(right);
    for (u32 index = 0; index < length; ++index)
    {
        if (leftBytes[index] != rightBytes[index])
        {
            return false;
        }
    }
    return true;
}

// Clears a byte sequence deterministically before a builder writes its records.
inline void VoxRlZeroBytes(void* destination, u32 length)
{
    u8* bytes = static_cast<u8*>(destination);
    for (u32 index = 0; index < length; ++index)
    {
        bytes[index] = 0;
    }
}

// Reads an unaligned little-endian u32 from portable image bytes.
inline u32 VoxRlReadU32(const void* source)
{
    const u8* bytes = static_cast<const u8*>(source);
    return static_cast<u32>(bytes[0]) |
        (static_cast<u32>(bytes[1]) << 8) |
        (static_cast<u32>(bytes[2]) << 16) |
        (static_cast<u32>(bytes[3]) << 24);
}

#endif
