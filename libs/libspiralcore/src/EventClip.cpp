// SPDX-License-Identifier: GPL-2.0-or-later
#include "EventClip.h"
#include "../../FrameGrid.h"
#include <algorithm>
#include <climits>
#include <cmath>
#include <set>
#include <iomanip>
#include <locale>
#include <sstream>

namespace Spiral
{
namespace Core
{
	EventClip::EventClip():
		m_Events(new Event[MaxEvents]),
		m_Count(0),
		m_Rate(48000),
		m_Length(0)
	{
	}

	EventClip::~EventClip()
	{
		delete[] m_Events;
	}

	void EventClip::Clear(unsigned rate)
	{
		m_Count = 0;
		m_Length = 0;
		m_Rate = std::max(1u, std::min(768000u, rate));
	}

	bool EventClip::Append(uint64_t frame, const Event &event)
	{
		if (!event.Valid() || m_Count == MaxEvents || frame >= Limit(m_Rate)
				|| (m_Count && m_Events[m_Count - 1].TimeStamp.Frame > frame))
			return false;

		m_Events[m_Count] = event;
		m_Events[m_Count++].TimeStamp.Frame = frame;
		m_Length = std::max(m_Length, uint32_t(frame + 1));

		return true;
	}

	void EventClip::Extend(uint64_t frames)
	{
		m_Length = std::max<uint64_t>(m_Length, std::min<uint64_t>(frames, Limit(m_Rate)));
	}

	void EventClip::SetLength(uint64_t frames)
	{
		const uint64_t last = m_Count ? m_Events[m_Count - 1].TimeStamp.Frame + 1 : 0;
		m_Length = std::max(last, std::min<uint64_t>(frames, Limit(m_Rate)));
	}

	void EventClip::Swap(EventClip &other)
	{
		std::swap(m_Events, other.m_Events);
		std::swap(m_Count, other.m_Count);
		std::swap(m_Rate, other.m_Rate);
		std::swap(m_Length, other.m_Length);
	}

	void EventClip::Notes(std::vector<NoteSpan> &notes) const
	{
		typedef std::pair<int, int> Identity;
		typedef std::pair<Identity, unsigned> SoundingNote;
		std::set<SoundingNote> held;
		notes.clear();

		for (unsigned i = 0; i < m_Count; ++i)
		{
			const Event &event = m_Events[i];

			if (event.Type == Event::Reset)
			{
				held.clear();

				continue;
			}

			if (event.Type != Event::NoteOn && event.Type != Event::NoteOff)
				continue;

			const Identity identity(event.Channel, event.ID);

			if (event.Type == Event::NoteOn)
			{
				NoteSpan note;
				note.Note = event;
				note.Start = m_Events[i].TimeStamp.Frame;
				note.OnEvent = i;
				note.End = m_Length;
				held.insert(SoundingNote(identity, (unsigned)notes.size()));
				notes.push_back(note);
			}
			else
			{
				const std::set<SoundingNote>::iterator oldest = held.lower_bound(SoundingNote(identity, 0));
				if (oldest == held.end() || oldest->first != identity)
					continue;

				NoteSpan &note = notes[oldest->second];
				note.End = m_Events[i].TimeStamp.Frame;
				note.OffEvent = i;
				held.erase(oldest);
			}
		}
	}

	bool EventClip::CopyBefore(const EventClip &source, uint64_t frame)
	{
		std::vector<NoteSpan> notes;

		source.Notes(notes);
		Clear(source.m_Rate);

		for (unsigned i = 0; i < source.m_Count && source.m_Events[i].TimeStamp.Frame < frame; ++i)
			if (!Append(source.m_Events[i].TimeStamp.Frame, source.m_Events[i]))
				return false;

		const unsigned kept = m_Count;

		for (size_t i = 0; i < notes.size(); ++i)
		{
			const NoteSpan &note = notes[i];

			if (note.OnEvent >= kept || (note.Closed() && note.OffEvent < kept))
				continue;

			Event off = note.Note;

			off.Type = Event::NoteOff;

			if (!Append(frame, off))
				return false;
		}

		Extend(std::min<uint64_t>(frame, source.m_Length));

		return true;
	}

	bool EventClip::AppendFrom(const EventClip &source, uint64_t frame)
	{
		if (source.m_Rate != m_Rate)
			return false;

		std::vector<NoteSpan> notes;

		Notes(notes);

		for (size_t i = 0; i < notes.size(); ++i)
			if (!notes[i].Closed())
			{
				Event off = notes[i].Note;

				off.Type = Event::NoteOff;

				if (!Append(frame, off))
					return false;
			}

		unsigned first = 0;

		while (first < source.m_Count && source.m_Events[first].TimeStamp.Frame < frame)
			++first;

		std::vector<bool> spent(source.m_Count, false);

		source.Notes(notes);

		for (size_t i = 0; i < notes.size(); ++i)
		{
			const NoteSpan &note = notes[i];

			if (note.OnEvent >= first || (note.Closed() && note.OffEvent < first))
				continue;

			if (note.Closed() && note.End == frame)
			{
				spent[note.OffEvent] = true;

				continue;
			}

			if (!Append(frame, note.Note))
				return false;
		}

		for (unsigned i = first; i < source.m_Count; ++i)
			if (!spent[i] && !Append(source.m_Events[i].TimeStamp.Frame, source.m_Events[i]))
				return false;

		Extend(source.m_Length);

		return true;
	}

	namespace
	{
		struct OrderedEvent
		{
			Event Value;
			uint64_t Frame;
			unsigned Original;

			OrderedEvent(const Event &value, uint64_t frame, unsigned original):
				Value(value),
				Frame(frame),
				Original(original)
			{
			}

			bool operator<(const OrderedEvent &other) const
			{
				return Frame < other.Frame;
			}
		};
	}

	bool EventClip::Rewrite(unsigned on, unsigned off, const Event *start, uint64_t startFrame, const Event *end,
			uint64_t endFrame)
	{
		std::vector<NoteSpan> before;
		Notes(before);
		std::vector<OrderedEvent> ordered;
		ordered.reserve(m_Count + 2);

		for (unsigned i = 0; i < m_Count; ++i)
		{
			if (i != on && i != off)
				ordered.push_back(OrderedEvent(m_Events[i], m_Events[i].TimeStamp.Frame, i));
			else if (start)
				ordered.push_back(i == on ? OrderedEvent(*start, startFrame, i) : OrderedEvent(*end, endFrame, i));
		}

		const bool adding = on == ~0u && start;

		if (adding)
		{
			on = m_Count;
			off = m_Count + 1;
			ordered.push_back(OrderedEvent(*start, startFrame, on));
			ordered.push_back(OrderedEvent(*end, endFrame, off));
		}

		std::stable_sort(ordered.begin(), ordered.end());
		EventClip next;
		next.Clear(m_Rate);
		std::vector<unsigned> position(m_Count + 2, ~0u);

		for (unsigned i = 0; i < ordered.size(); ++i)
		{
			if (!next.Append(ordered[i].Frame, ordered[i].Value))
				return false;

			position[ordered[i].Original] = i;
		}

		next.Extend(m_Length);
		std::vector<NoteSpan> after;
		next.Notes(after);
		std::vector<unsigned> partners(next.Count(), ~0u);

		for (unsigned i = 0; i < after.size(); ++i)
			partners[after[i].OnEvent] = after[i].OffEvent;

		for (unsigned i = 0; i < before.size(); ++i)
		{
			const NoteSpan &note = before[i];

			if (!start && note.OnEvent == on)
				continue;

			const unsigned expected = note.Closed() ? position[note.OffEvent] : ~0u;

			if (partners[position[note.OnEvent]] != expected)
				return false;
		}

		if (adding && partners[position[on]] != position[off])
			return false;

		Swap(next);

		return true;
	}

	static float Frequency(unsigned key)
	{
		return (float)(440.0 * std::pow(2.0, (int(key) - 69) / 12.0));
	}

	bool EventClip::EditNote(unsigned on, uint64_t start, uint64_t end, unsigned key, float velocity, bool erase)
	{
		NoteSpan previous;
		Event replacement;
		return EditNote(on, start, end, key, velocity, erase, previous, replacement);
	}

	bool EventClip::EditNote(unsigned on, uint64_t start, uint64_t end, unsigned key, float velocity, bool erase,
			NoteSpan &previous, Event &replacement)
	{
		std::vector<NoteSpan> notes;
		Notes(notes);

		for (unsigned i = 0; i < notes.size(); ++i)
		{
			const NoteSpan &note = notes[i];

			if (note.OnEvent != on)
				continue;

			previous = note;
			if (erase)
				return Rewrite(on, note.OffEvent, NULL, 0, NULL, 0);

			if (!note.Closed() || end < start || key > 127 || velocity <= 0 || velocity > 1)
				return false;

			Event first = m_Events[on];
			Event last = m_Events[note.OffEvent];

			if (key != unsigned(first.NoteNum))
				first.Frequency = last.Frequency = Frequency(key);

			first.NoteNum = last.NoteNum = key;
			first.Volume = velocity;
			replacement = first;
			replacement.TimeStamp.Frame = start;

			return Rewrite(on, note.OffEvent, &first, start, &last, end);
		}

		return false;
	}

	static bool EarlierFrame(const Event &left, const Event &right)
	{
		return left.TimeStamp.Frame < right.TimeStamp.Frame;
	}

	bool EventClip::AddNote(uint64_t start, uint64_t end, unsigned channel, unsigned key, float velocity)
	{
		Event added;
		return AddNote(start, end, channel, key, velocity, added);
	}

	bool EventClip::AddNote(uint64_t start, uint64_t end, unsigned channel, unsigned key, float velocity, Event &added)
	{
		if (end < start || channel > 15 || key > 127 || velocity <= 0 || velocity > 1)
			return false;

		int identity = 0;

		for (unsigned i = 0; i < m_Count; ++i)
			identity = std::max(identity, m_Events[i].ID);

		if (identity == INT_MAX)
			return false;

		Event first;
		first.ID = identity + 1;
		first.Channel = channel;
		first.NoteNum = key;
		first.Frequency = Frequency(key);
		first.Volume = velocity;
		Event last = first;
		last.Type = Event::NoteOff;
		if (!first.Valid() || m_Count + 2 > MaxEvents || end >= Limit(m_Rate))
			return false;

		first.TimeStamp.Frame = start;
		last.TimeStamp.Frame = end;
		added = first;

		Event *const stop = m_Events + m_Count;
		Event *const on = std::upper_bound(m_Events, stop, first, EarlierFrame);
		Event *const off = std::upper_bound(on, stop, last, EarlierFrame);
		for (const Event *event = on; event != off; ++event)
			if (event->Type == Event::Reset)
				return false;

		std::copy_backward(off, stop, stop + 2);
		std::copy_backward(on, off, off + 1);
		*on = first;
		off[1] = last;
		m_Count += 2;
		Extend(m_Events[m_Count - 1].TimeStamp.Frame + uint64_t(1));

		return true;
	}

	uint64_t EventClip::QuantizedStart(uint64_t frame, double step, uint64_t loopEnd)
	{
		if (!(step > 0))
			return frame;

		const uint64_t start = uint64_t(FrameGrid::Nearest(frame, step));
		return loopEnd && frame < loopEnd && start >= loopEnd ? 0 : start;
	}

	bool EventClip::SnapStarts(uint64_t first, uint64_t stop, double step, uint64_t loopEnd)
	{
		if (!(step > 0) || first >= stop || !Count())
			return false;

		std::vector<NoteSpan> notes;
		Notes(notes);
		bool changed = false;

		for (size_t i = 0; i < notes.size(); ++i)
		{
			const NoteSpan &note = notes[i];
			const uint64_t from = note.Note.TimeStamp.Frame;
			if (from < first || from >= stop)
				continue;

			const uint64_t to = std::max(first, QuantizedStart(from, step, loopEnd));
			const uint64_t end = to + (note.End - from);
			if (to == from || end >= Limit(Rate()))
				continue;

			m_Events[note.OnEvent].TimeStamp.Frame = to;
			if (note.Closed())
				m_Events[note.OffEvent].TimeStamp.Frame = end;
			Extend(end + 1);
			changed = true;
		}

		if (changed)
			std::stable_sort(m_Events, m_Events + Count(), EarlierFrame);
		return changed;
	}

	bool EventClip::ArrangeRows()
	{
		int last[128];
		std::fill(last, last + 128, -1);
		bool overlap = false;

		for (unsigned i = 0; i < Count(); ++i)
		{
			const Event &event = At(i);
			if (event.Type == Event::Reset)
				std::fill(last, last + 128, -1);
			else if (event.Type == Event::NoteOn)
			{
				int &key = last[event.NoteNum];
				if (key >= 0)
				{
					overlap = true;
					break;
				}

				key = i;
			}
			else if (event.Type == Event::NoteOff)
			{
				int &key = last[event.NoteNum];
				if (key >= 0 && At(key).Channel == event.Channel && At(key).ID == event.ID)
					key = -1;
			}
		}

		if (!overlap)
			return false;

		std::vector<NoteSpan> notes;
		Notes(notes);
		std::vector<int> release(Count(), -1);
		std::vector<bool> omit(Count(), false);
		std::fill(last, last + 128, -1);
		unsigned scan = 0, removed = 0, inserted = 0;

		for (unsigned i = 0; i < notes.size(); ++i)
		{
			const NoteSpan &note = notes[i];
			while (scan < note.OnEvent)
				if (At(scan++).Type == Event::Reset)
					std::fill(last, last + 128, -1);

			int &index = last[note.Note.NoteNum];
			const int previous = index;
			index = i;
			if (previous < 0)
				continue;

			const NoteSpan &prior = notes[previous];
			if (prior.Closed() && prior.OffEvent < note.OnEvent)
				continue;

			if (prior.Closed())
			{
				omit[prior.OffEvent] = true;
				++removed;
			}

			if (prior.Note.TimeStamp.Frame == note.Note.TimeStamp.Frame)
			{
				omit[prior.OnEvent] = true;
				++removed;
			}
			else
			{
				release[note.OnEvent] = previous;
				++inserted;
			}
		}

		if (!removed && !inserted)
			return false;

		if (Count() - removed + inserted > MaxEvents)
			return false;

		std::vector<Event> ordered;
		ordered.reserve(Count() - removed + inserted);

		for (unsigned i = 0; i < Count(); ++i)
		{
			if (release[i] >= 0)
			{
				const NoteSpan &previous = notes[release[i]];
				Event off = previous.Closed() ? At(previous.OffEvent) : previous.Note;
				off.Type = Event::NoteOff;
				off.TimeStamp.Frame = At(i).TimeStamp.Frame;
				ordered.push_back(off);
			}

			if (!omit[i])
				ordered.push_back(At(i));
		}

		std::copy(ordered.begin(), ordered.end(), m_Events);
		m_Count = ordered.size();
		return true;
	}
}
}
