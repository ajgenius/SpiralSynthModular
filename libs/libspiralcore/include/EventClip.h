// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRALCORE_EVENT_CLIP_H
#define SPIRALCORE_EVENT_CLIP_H

#include <limits>
#include "Event.h"
#include <stdint.h>
#include <string>
#include <vector>

namespace Spiral
{
namespace Core
{
	struct NoteSpan
	{
		Event Note;
		uint64_t Start, End;
		unsigned OnEvent, OffEvent;
		NoteSpan(): Start(0), End(0), OnEvent(~0u), OffEvent(~0u) {}
		bool Closed() const
		{
			return OffEvent != ~0u;
		}
	};

	class EventClip
	{
	public:
		enum
		{
			MaxEvents = 65536
		};

		EventClip();
		~EventClip();

		static uint32_t Limit(unsigned rate)
		{
			const uint64_t day = uint64_t(rate) * 86400;
			const uint32_t maximum = std::numeric_limits<uint32_t>::max();
			return day < maximum ? uint32_t(day) : maximum;
		}

		void Clear(unsigned rate);
		bool Append(uint64_t frame, const Event &event);
		const Event &At(unsigned index) const
		{
			return m_Events[index];
		}

		uint64_t FrameAt(unsigned index) const
		{
			return m_Events[index].TimeStamp.Frame;
		}

		unsigned Count() const { return m_Count; }
		unsigned Rate() const { return m_Rate; }
		uint64_t Length() const { return m_Length; }
		void Extend(uint64_t frames);
		void SetLength(uint64_t frames);
		void Notes(std::vector<NoteSpan> &notes) const;
		bool EditNote(unsigned on, uint64_t start, uint64_t end, unsigned key, float velocity, bool erase = false);
		bool AddNote(uint64_t start, uint64_t end, unsigned channel, unsigned key, float velocity);

		bool EditNote(unsigned on, uint64_t start, uint64_t end, unsigned key, float velocity, bool erase,
				NoteSpan &previous, Event &replacement);
		bool AddNote(uint64_t start, uint64_t end, unsigned channel, unsigned key, float velocity, Event &added);

		bool CopyBefore(const EventClip &source, uint64_t frame);
		bool AppendFrom(const EventClip &source, uint64_t frame);
		bool ArrangeRows();
		static uint64_t QuantizedStart(uint64_t frame, double step, uint64_t loopEnd);
		bool SnapStarts(uint64_t first, uint64_t stop, double step, uint64_t loopEnd);
		void Swap(EventClip &other);

	private:
		EventClip(const EventClip &);
		EventClip &operator=(const EventClip &);
		bool Rewrite(unsigned on, unsigned off, const Event *start, uint64_t startFrame, const Event *end,
				uint64_t endFrame);

		Event *m_Events;
		unsigned m_Count, m_Rate;
		uint32_t m_Length;
	};
}
}

#endif
