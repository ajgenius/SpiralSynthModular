// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <vector>

class PatternSource
{
public:
	struct Note {
		float start, length;
		int key, type;
		bool on;
		Note(float t, int k, float l, int kind): start(t), length(l), key(k), type(kind), on(false) {}
	};
	struct Pattern {
		int type, gridX, gridY, pixels, pos, last, beats;
		float zoom, begin, end, bar;
		std::vector<Note> notes;

		Pattern() : type(1), gridX(0), gridY(10), pixels(100), pos(0), last(0),
		    beats(4), zoom(1), begin(1), end(2), bar(1) {}
	};
	struct Snapshot {
		int pattern;
		unsigned revision;
		float time, speed, length;
		bool cut, update;
		Pattern map;

		Snapshot() : pattern(0), revision(0), time(0), speed(1), length(10),
		    cut(false), update(true) {}
	};
	enum Command { PATTERN=1, LENGTH, SPEED, ZOOM, UPDATE, NOTE_CUT, CLEAR, ADD_NOTE, EDIT_NOTE, DELETE_NOTE };
	virtual void Erase(int pattern, int index)=0;
	virtual ~PatternSource() {}
	virtual bool Read(Snapshot &out)=0;
	virtual void Edit(int pattern, int index, const Note &note)=0;
};
