#ifndef SPIRALCORE_FINITE_H
#define SPIRALCORE_FINITE_H

#include <limits>
#include <stdint.h>
#include <string.h>

namespace Spiral
{
namespace Core
{
// Nonnegative IEEE encodings sort numerically. Inspect the bits before operating on a signaling NaN.
inline bool InKnobRange(float value, float maximum)
{
	uint32_t bits, limit;
	memcpy(&bits, &value, sizeof(bits));
	memcpy(&limit, &maximum, sizeof(limit));
	return bits <= limit || bits == 0x80000000u;
}

inline bool InKnobRange(double value, double maximum)
{
	uint64_t bits, limit;
	memcpy(&bits, &value, sizeof(bits));
	memcpy(&limit, &maximum, sizeof(limit));
	return bits <= limit || bits == UINT64_C(0x8000000000000000);
}

inline bool IsFinite(float value)
{
	const float limit = std::numeric_limits<float>::max();
	return value == value && value >= -limit && value <= limit;
}
}
}

#endif
