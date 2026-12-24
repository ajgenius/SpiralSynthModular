// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRALCORE_SHARED_VALUE_H
#define SPIRALCORE_SHARED_VALUE_H
#include "ThreadCompatibility.h"
#include <cstring>
#include <stdint.h>

namespace Spiral
{
namespace Core
{
// A small plain struct that any thread can read whole without waiting for a lock.
template <class T> class SharedValue
{
public:
	SharedValue() : m_Count(0), m_Busy(0) {}

	// Does nothing and returns false while another thread is setting it.
	bool Set(const T &value)
	{
		if (m_Busy.exchange(1, SSMCompat::Acquire))
			return false;

		uint32_t words[Words] = {0};
		std::memcpy(words, &value, sizeof(value));

		// Fill the copy that isn't current, then make it current.
		const unsigned next = m_Count.load(SSMCompat::Relaxed) + 1;
		for (unsigned n = 0; n < Words; ++n)
			m_Copies[next & 1][n].store(words[n], SSMCompat::Release);

		m_Count.store(next, SSMCompat::Release);
		m_Busy.store(0, SSMCompat::Release);
		return true;
	}

	T Get() const
	{
		// A copy is only refilled after the other has become current.
		uint32_t words[Words];
		unsigned count;
		do
		{
			count = m_Count.load(SSMCompat::Acquire);
			for (unsigned n = 0; n < Words; ++n)
				words[n] = m_Copies[count & 1][n].load(SSMCompat::Acquire);
		}
		while (m_Count.load(SSMCompat::Relaxed) != count);

		T value;
		std::memcpy(&value, words, sizeof(value));
		return value;
	}

private:
	enum { Words = (sizeof(T) + sizeof(uint32_t) - 1) / sizeof(uint32_t) };
	SSMCompat::Atomic<uint32_t> m_Copies[2][Words];
	SSMCompat::Atomic<unsigned> m_Count, m_Busy;
	SharedValue(const SharedValue &);
	SharedValue &operator=(const SharedValue &);
};
}
}
#endif
