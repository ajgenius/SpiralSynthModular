// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include "EventBuffer.h"
#include <algorithm>
#include <bitset>
#include <cmath>
#include <climits>
#include <vector>

class SequencerInput
{
	typedef Spiral::Core::Event Event;
	struct Key
	{
		int original, merged;
	};
	std::vector<Key> keys;
	Event note;
	int next;
	bool high, captured;

	int Available(int first, bool cable) const
	{
		const int slots = Spiral::Core::EventBuffer::Capacity + 2;
		if (first > INT_MAX - slots)
			first = 0;
		std::bitset<slots> busy;

		if (high && unsigned(note.ID - first) < slots)
			busy.set(note.ID - first);
		for (size_t i = 0; i < keys.size(); ++i)
		{
			const Key &key = keys[i];
			if (unsigned(key.merged - first) >= slots)
				continue;

			if (cable && key.original == first && key.merged == first)
				continue;

			busy.set(key.merged - first);
		}

		int offset = 0;
		while (busy[offset])
			++offset;
		return first + offset;
	}

public:
	SequencerInput() : next(0), high(false), captured(false)
	{
		keys.reserve(Spiral::Core::EventBuffer::Capacity);
	}

	void BeginTake(int first = 0)
	{
		next = first;
	}

	bool Changed(float gate) const
	{
		return (gate > .1f) != high;
	}

	bool Captured() const { return captured; }

	void Reset()
	{
		keys.clear();
		high = captured = false;
	}

	bool Cable(Event &event)
	{
		if (event.Type == Event::Reset)
			keys.clear();
		if (event.Channel != 0)
			return true;

		if (event.Type == Event::NoteOn)
		{
			if (keys.size() == keys.capacity())
				return false;

			const int id = Available(event.ID, true);
			const Key key = {event.ID, id};
			keys.push_back(key);
			event.ID = id;
		}
		else if (event.Type == Event::NoteOff)
		{
			for (std::vector<Key>::iterator i = keys.begin(); i != keys.end(); ++i)
			{
				if (i->original != event.ID)
					continue;

				event.ID = i->merged;
				keys.erase(i);
				return true;
			}

			return false;
		}
		else if (event.Type == Event::Controller && (event.Parameter == 120 || event.Parameter == 123))
			keys.clear();
		return true;
	}

	const Event &Edge(float hz, float gate, bool &record)
	{
		if (!high)
		{
			const double key = hz > 0 ? std::floor(69 + 12 * std::log(hz / 440.0) / std::log(2.0) + .5) : 0;
			note = Event();
			note.ID = Available(next, false);
			next = note.ID == INT_MAX ? 0 : note.ID + 1;
			note.NoteNum = int(std::min(127.0, std::max(0.0, key)));
			note.Frequency = float(440.0 * std::pow(2.0, (note.NoteNum - 69) / 12.0));
			note.Volume = std::min(1.f, gate);
			captured = record;
		}
		else
		{
			note.Type = Event::NoteOff;
			record = captured;
			captured = false;
		}

		high = !high;
		return note;
	}

	bool Finish(Event &off)
	{
		if (!captured)
			return false;

		captured = false;
		off = note;
		off.Type = Event::NoteOff;
		return true;
	}
};
