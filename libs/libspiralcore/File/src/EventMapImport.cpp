// SPDX-License-Identifier: GPL-2.0-or-later
#include "EventMapImport.h"
#include "ScoreProperty.h"
#include "EventList.h"
#include "NoteTable.h"
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <locale>
#include <sstream>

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
		std::ostringstream written;
		written.imbue(std::locale::classic());
		written << std::setprecision(9) << tag << ' ' << mode << ' ' << zoom << ' ' << grid << ' ' << gridY
				<< ' ' << pixels
		     << ' ' << startLoop << ' ' << endLoop << ' ' << position << ' ' << previous << ' ' << bar << ' ' << beats
		     << ' ' << count;
		for (int i = 0; i < count; ++i)
		{
			float start, duration;
			int key, type;
			r.Value(start).Value(key).Value(duration).Value(type);

			if (r.Failed() || !(start >= 0 && start <= 86400) ||
			    !std::isfinite(duration) || key < 0 || key > 127) return false;
			if (duration > 86400 || start * pixels >= 2147483648.f || duration * pixels >= 2147483648.f)
				return false;

			written << ' ' << start << ' ' << key << ' ' << duration << ' ' << type;
		}

		EventList list;
		std::istringstream in(written.str());
		in.imbue(std::locale::classic());

		if (!(in >> list))
			return false;

		std::vector<Event> events;
		for (std::map<int, ListedEvent>::const_iterator i = list.Events.begin(); i != list.Events.end(); ++i)
		{
			if (i->second.Length <= 0)
				continue;

			Event e;
			e.ID = i->second.ID + 1;
			e.NoteNum = i->second.Group;
			e.Frequency = NoteTable[i->second.Group];
			e.TimeStamp.Frame = uint64_t(double(i->second.Start) * Ticks + .5);
			events.push_back(e);
			e.Type = Event::NoteOff;
			e.TimeStamp.Frame = uint64_t(double(i->second.Start + i->second.Length) * Ticks + .5);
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
	    .Value(1).Key("RECORD SNAP", "ToggleProperty")
	    .Value(pattern).Key("RESUME SEQUENCE", "UnsignedProperty")
	    .Value(uint32_t(double(phase) * Ticks + .5)).Key("RESUME FRAME", "UnsignedProperty")
	    .Value(shown).Key("ZOOM", "FloatProperty")
	    .Value(1).Key("SEQUENCER PORTS", "ToggleProperty");
	return true;
}

} } }
