// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_SCORE_PROPERTY_H
#define SPIRAL_SCORE_PROPERTY_H
#include "EventClip.h"
#include "Property.h"

namespace Spiral { namespace Core {

class EventProperty : public Property
{
public:
	EventProperty(): Property(WriteOnly) {}
	Event Data;
	virtual std::string ClassName()
	{
		return "EventProperty";
	}

	virtual Property *Duplicate()
	{
		return new EventProperty(*this);
	}

	virtual void CopyValue(const Property &other);
	virtual bool Describe(Description &out) const;
	virtual bool Restore(Description::Reader &in);
	void DescribeRow(PropertyDescription &row) const;
	bool ReadRow(const PropertyDescription &row);
};

struct EventSequence
{
	std::vector<Event> Events;
	unsigned Rate;
	uint32_t Length, ContentEnd, ManualEnd;
	bool Automatic;
	double Tempo;
	int Grid;
	EventSequence(): Rate(0), Length(0), ContentEnd(0), ManualEnd(0), Automatic(true), Tempo(0), Grid(3) {}
	void Capture(const EventClip &clip);
	void Open(EventClip &clip) const;
	void AppendTo(ListProperty &patterns) const;
	static bool RestorePatterns(Description::Reader &reader, ListProperty &patterns,
	                            std::vector<EventSequence> &result);
};

}}
#endif
