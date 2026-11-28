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
inline bool InKnobRange(float value, float minimum, float maximum)
{
	uint32_t bits, lower, upper;
	memcpy(&bits, &value, sizeof(bits));
	memcpy(&lower, &minimum, sizeof(lower));
	memcpy(&upper, &maximum, sizeof(upper));
	return (bits >= lower && bits <= upper) || (lower == 0 && bits == 0x80000000u);
}

inline bool InKnobRange(double value, double minimum, double maximum)
{
	uint64_t bits, lower, upper;
	memcpy(&bits, &value, sizeof(bits));
	memcpy(&lower, &minimum, sizeof(lower));
	memcpy(&upper, &maximum, sizeof(upper));
	return (bits >= lower && bits <= upper) || (lower == 0 && bits == UINT64_C(0x8000000000000000));
}

inline bool InKnobRange(float value, float maximum)
{
	return InKnobRange(value, 0.0f, maximum);
}

inline bool InKnobRange(double value, double maximum)
{
	return InKnobRange(value, 0.0, maximum);
}

inline bool IsFinite(float value)
{
	const float limit = std::numeric_limits<float>::max();
	return value == value && value >= -limit && value <= limit;
}
}
}

#endif
