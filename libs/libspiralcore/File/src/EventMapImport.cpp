// SPDX-License-Identifier: GPL-2.0-or-later
#include "EventMapImport.h"
#include "ScoreProperty.h"
#include "NoteTable.h"
#include <algorithm>
#include <cmath>

namespace Spiral { namespace Core { namespace EventMapImport {

static bool Earlier(const Event &a, const Event &b)
{
	return a.TimeStamp.Frame < b.TimeStamp.Frame;
}

bool Convert(const Description &old, Description &roll)
{
	const int version = old.Version();
	const size_t marker = version == 1 ? 1 : 7;
	if ((version != 1 && version != 2) || old.Values().size() <= marker ||
	    old.Values()[marker] != "EventMap") return false;

	Description::Reader r(old, 1, old.Values().size());
	float phase = 0, length = 10, speed = 1;
	int loop = 1, cut = 0, pattern = 0;

	if (version == 2)
		r.Value(phase).Value(length).Value(speed).Value(loop).Value(cut).Value(pattern);
	if (!(phase >= 0 && phase <= 86400 && length > 0 && length <= 86400) ||
	    !std::isfinite(speed) || pattern < 0 || pattern >= Patterns) return false;

	ListProperty patterns(Property::WriteOnly);
	patterns.SetKey("PATTERNS");
	EventClip clip;
	unsigned total = 0;
	float shown = 1;
	bool hasGrid = false;

	for (int slot = 0; slot < Patterns; ++slot)
	{
		std::string tag;
		int mode, grid, gridY, pixels, position, previous, beats, count;
		float zoom, startLoop, endLoop, bar;
		r.Value(tag).Value(mode).Value(zoom).Value(grid).Value(gridY).Value(pixels)
		 .Value(startLoop).Value(endLoop).Value(position).Value(previous).Value(bar).Value(beats).Value(count);
		if (r.Failed() || tag != "EventMap" || pixels <= 0 || grid < 0 ||
		    count < 0 || unsigned(count) > (EventClip::MaxEvents - total) / 2) return false;
		if (slot == pattern)
			shown = zoom;

		std::vector<Event> events;
		events.reserve(2 * count);
		for (int i = 0; i < count; ++i)
		{
			float start, duration;
			int key, type;
			r.Value(start).Value(key).Value(duration).Value(type);

			if (r.Failed() || !(start >= 0 && start <= 86400) || !std::isfinite(duration) ||
			    duration > 86400 || key < 0 || key > 127)
				return false;
			if (duration <= 0)
				continue;

			// The old roll stored times before drawing them on the pixel grid.
			const uint64_t first = uint64_t(double(start) * Ticks + .5);
			const uint64_t last = uint64_t((double(start) + duration) * Ticks + .5);
			Event e;
			e.ID = i + 1;
			e.NoteNum = key;
			e.Frequency = NoteTable[key];
			e.TimeStamp.Frame = first;
			events.push_back(e);
			e.Type = Event::NoteOff;
			e.TimeStamp.Frame = std::max(first + 1, last);
			events.push_back(e);
		}

		std::stable_sort(events.begin(), events.end(), Earlier);
		clip.Clear(ClipRate);

		for (size_t i = 0; i < events.size(); ++i)
			if (!clip.Append(events[i].TimeStamp.Frame, events[i]))
				return false;

		total += clip.Count();
		const uint64_t end = std::max<uint64_t>(1, uint64_t(double(length) * Ticks + .5));
		clip.Extend(end);
		static const int notes[] = {3, 2, 0, 4};
		static const double quarters[] = {.25, .5, 1, 2};
		int note = -1;
		double tempo = 0;

		for (unsigned n = 0; grid && note < 0 && n < 4; ++n)
		{
			const double seconds = double(grid) / pixels * Ticks / ClipRate;
			const double implied = 60 * quarters[n] / seconds;

			if (implied >= SlowestTempo && implied <= FastestTempo)
			{
				note = notes[n];
				tempo = implied;
				hasGrid = true;
			}
		}

		EventSequence seq;
		seq.Capture(clip);
		seq.ManualEnd = end;
		seq.Automatic = false;
		seq.Grid = note;
		seq.Tempo = tempo;
		seq.AppendTo(patterns);
	}

	if (r.More() || r.Failed())
		return false;

	roll = Description();
	roll.Value(5);
	patterns.Describe(roll);
	roll.Value(1).Key("SEQUENCE MODE", "ToggleProperty")
	    .Value(speed).Key("SPEED", "FloatProperty")
	    .Value(cut ? 1 : 0).Key("NOTE CUT", "ToggleProperty")
	    .Value(hasGrid ? 1 : 0).Key("RECORD SNAP", "ToggleProperty")
	    .Value(pattern).Key("RESUME SEQUENCE", "UnsignedProperty")
	    .Value(uint32_t(double(phase) * Ticks + .5)).Key("RESUME FRAME", "UnsignedProperty")
	    .Value(shown).Key("ZOOM", "FloatProperty")
	    .Value(1).Key("SEQUENCER PORTS", "ToggleProperty");
	return true;
}

} } }
