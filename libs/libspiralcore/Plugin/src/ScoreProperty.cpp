// SPDX-License-Identifier: GPL-2.0-or-later
#include "ScoreProperty.h"
#include "EventMapImport.h"
#include <algorithm>
#include <iomanip>
#include <limits>
#include <sstream>

namespace Spiral { namespace Core {
namespace {
template<class T> static void put(PropertyDescription &p, const std::string &key, T value)
{
	std::ostringstream out;
	out.imbue(std::locale::classic());
	out << std::setprecision(sizeof(T) == sizeof(double) ? 17 : 9) << value;
	p.SetValue(key, out.str());
}

template<class T> static bool get(const PropertyDescription &p, const std::string &key, T &value, bool required = false)
{
	std::map<std::string, std::string>::const_iterator field = p.Values.find(key);
	if (field == p.Values.end())
		return !required;

	std::istringstream in(field->second);
	in.imbue(std::locale::classic());
	if (!std::numeric_limits<T>::is_signed && field->second.find('-') != std::string::npos)
		return false;
	return (in >> value) && in.eof();
}

template<class T> static bool field(PropertyDescription *out, const PropertyDescription &in, const std::string &key,
	T &value, T base)
{
	if (!out)
		return get(in, key, value);

	if (value != base)
		put(*out, key, value);
	return true;
}

static bool fields(PropertyDescription *out, const PropertyDescription &in, Event &e, const Event &base)
{
	int message = int(e.Message);
	if (!field(out, in, "message", message, int(base.Message)) || message < -128 || message > 127)
		return false;

	e.Message = char(message);
	return field(out, in, "id", e.ID, base.ID)
		&& field(out, in, "channel", e.Channel, base.Channel)
		&& field(out, in, "key", e.NoteNum, base.NoteNum)
		&& field(out, in, "frequency", e.Frequency, base.Frequency)
		&& field(out, in, "velocity", e.Volume, base.Volume)
		&& field(out, in, "parameter", e.Parameter, base.Parameter)
		&& field(out, in, "amount", e.Value, base.Value)
		&& field(out, in, "slide", e.SlideFrequency, base.SlideFrequency)
		&& field(out, in, "pan", e.Pan, base.Pan)
		&& field(out, in, "position", e.Position, base.Position);
}

}

void EventProperty::DescribeRow(PropertyDescription &row) const
{
	put(row, "frame", uint32_t(Data.TimeStamp.Frame));
	put(row, "kind", int(Data.Type));
	Event event = Data;
	fields(&row, row, event, Event());
}

bool EventProperty::ReadRow(const PropertyDescription &row)
{
	int kind;
	Event data;
	if (row.Type != "event" || !row.Children.empty() || !get(row, "frame", data.TimeStamp.Frame, true)
	    || data.TimeStamp.Frame > std::numeric_limits<uint32_t>::max()
	    || !get(row, "kind", kind, true) || kind < Event::NoteOn || kind > Event::Reset
	    || !fields(NULL, row, data, Event()))
		return false;

	data.Type = Event::Kind(kind);
	if (!data.Valid())
		return false;

	Data = data;
	return true;
}

void EventProperty::CopyValue(const Property &other)
{
	const EventProperty *p = dynamic_cast<const EventProperty *>(&other);
	if (!p)
		return InvalidPropertyCopy(other);

	Data = p->Data;
}

bool EventProperty::Describe(Description &out) const
{
	if (Data.TimeStamp.Frame > std::numeric_limits<uint32_t>::max())
		return false;

	DescribeRow(out.AddTree(GetKey(), "event", "EventProperty"));
	return true;
}

bool EventProperty::Restore(Description::Reader &in)
{
	const PropertyDescription *node = in.Tree(GetKey());
	return node && ReadRow(*node);
}

void EventSequence::Capture(const EventClip &clip)
{
	Rate = clip.Rate();
	Length = clip.Length();
	Events.clear();
	if (clip.Count())
		Events.assign(&clip.At(0), &clip.At(0) + clip.Count());
}

void EventSequence::Open(EventClip &clip) const
{
	clip.Clear(Rate);
	for (size_t j = 0; j < Events.size(); ++j)
		clip.Append(Events[j].TimeStamp.Frame, Events[j]);
	clip.Extend(Length);
}

namespace {
enum { RateField, LengthField, TempoField, GridField, AutoField, EndField, EventsField };

void AddField(VectorProperty &pattern, Property *field, const char *label)
{
	field->SetLabel(label);
	pattern.Adopt(field);
}
}

void EventSequence::AppendTo(ListProperty &patterns) const
{
	VectorProperty *pattern = new VectorProperty(Property::WriteOnly);
	patterns.Adopt(pattern);
	const int flags = Property::WriteOnly;
	const uint32_t maximum = std::numeric_limits<uint32_t>::max();
	AddField(*pattern, new UnsignedProperty(flags, Rate, 1, 768000, 1, 1), "Rate");
	AddField(*pattern, new UnsignedProperty(flags, Length, 0, maximum, 1, 1), "Length");
	AddField(*pattern, new FloatProperty(flags, Tempo, 0, 900, .01f, 1), "Tempo");
	AddField(*pattern, new SignedProperty(flags, Grid, -1, 5, 1, 1), "Grid");
	AddField(*pattern, new ToggleProperty(flags, Automatic), "Automatic End");
	AddField(*pattern, new UnsignedProperty(flags, ManualEnd, 0, maximum, 1, 1), "End");
	ListProperty *events = new ListProperty(flags);
	AddField(*pattern, events, "Events");

	for (size_t i = 0; i < Events.size(); ++i)
	{
		EventProperty *item = new EventProperty;
		item->Data = Events[i];
		events->Adopt(item);
	}
}

bool EventSequence::RestorePatterns(Description::Reader &reader, ListProperty &patterns,
                                    std::vector<EventSequence> &result)
{
	ListProperty prototype(Property::WriteOnly);
	EventSequence().AppendTo(prototype);

	while (patterns.size())
		patterns.RemoveLast();
	if (!patterns.ResizeFor(reader, *prototype[0], EventMapImport::Patterns) || !patterns.size())
		return false;

	std::vector<EventSequence> loaded(patterns.size());
	unsigned remaining = EventClip::MaxEvents;
	EventProperty item;

	for (unsigned i = 0; i < patterns.size(); ++i)
	{
		EventSequence &seq = loaded[i];
		VectorProperty &fields = *static_cast<VectorProperty *>(patterns[i]);
		ListProperty &events = *static_cast<ListProperty *>(fields[EventsField]);

		for (int k = 0; k < EventsField; ++k)
			if (reader.Find(fields[k]->GetKey()) < 0)
				return false;

		if (!reader.HasShape(events.GetKey()) || !events.ResizeFor(reader, item, remaining)
		    || !fields.Restore(reader)) return false;
		remaining -= events.size();
		seq.Rate = static_cast<UnsignedProperty *>(fields[RateField])->Value.AsUnsigned;
		seq.Length = static_cast<UnsignedProperty *>(fields[LengthField])->Value.AsUnsigned;
		seq.Tempo = static_cast<FloatProperty *>(fields[TempoField])->Value.AsFloat;
		seq.Grid = static_cast<SignedProperty *>(fields[GridField])->Value.AsSigned;
		seq.Automatic = static_cast<ToggleProperty *>(fields[AutoField])->Value.AsBoolean;
		seq.ManualEnd = static_cast<UnsignedProperty *>(fields[EndField])->Value.AsUnsigned;

		if (!seq.Rate || seq.Rate > 768000 || seq.Length > EventClip::Limit(seq.Rate)
		    || seq.ManualEnd > EventClip::Limit(seq.Rate) || seq.Grid < -1 || seq.Grid > 5
		    || (seq.Tempo && !(seq.Tempo >= 5 && seq.Tempo <= 900))) return false;
		seq.Events.reserve(events.size());
		for (unsigned j = 0; j < events.size(); ++j)
		{
			const Event &event = static_cast<EventProperty *>(events[j])->Data;
			if (event.TimeStamp.Frame >= seq.Length || (j && event.TimeStamp.Frame < seq.Events.back().TimeStamp.Frame))
				return false;

			seq.Events.push_back(event);
		}
	}

	result.swap(loaded);
	return true;
}

}}
