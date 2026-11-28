#ifndef SPIRALCORE_FINITE_H
#define SPIRALCORE_FINITE_H

#include <limits>
#include <stdint.h>
#include <string.h>

namespace Spiral
{
namespace Core
{

// Order IEEE encodings as unsigned integers so even signaling NaNs can be checked safely.
template<typename Bits, typename Float>
inline Bits KnobRangeKey(Float value)
{
	Bits bits;
	memcpy(&bits, &value, sizeof(bits));
	const Bits sign = Bits(1) << (std::numeric_limits<Bits>::digits - 1);
	const Bits magnitude = bits & ~sign;
	// Both signs of zero have the same key.
	return (bits & sign) ? sign - magnitude : sign + magnitude;
}

inline bool InKnobRange(float value, float minimum, float maximum)
{
	const uint32_t key = KnobRangeKey<uint32_t>(value);
	return KnobRangeKey<uint32_t>(minimum) <= key && key <= KnobRangeKey<uint32_t>(maximum);
}

inline bool InKnobRange(double value, double minimum, double maximum)
{
	const uint64_t key = KnobRangeKey<uint64_t>(value);
	return KnobRangeKey<uint64_t>(minimum) <= key && key <= KnobRangeKey<uint64_t>(maximum);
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
