// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_PANELS_LEVEL_GRID_H
#define SPIRAL_PANELS_LEVEL_GRID_H

#include "NoteGrid.h"

namespace Spiral
{
	namespace Panels
	{
		struct GridLevel
		{
			double Value, Low, High;
			bool Locked;
			GridLevel(): Value(0), Low(-1), High(1), Locked(false) {}
		};

		class LevelGrid: public NoteGrid
		{
		public:
			LevelGrid();

			std::vector<GridLevel> Levels;

			bool Open(int column) const;
			double Base(int column) const;
			double LevelAt(int column, double y) const;
			double LevelY(int column, double level) const;
			bool SetLevel(int column, double level);

			std::vector<int> Begin(double x, double y);
			std::vector<int> DrawTo(double x, double y);
			void Finish();
			bool Drawing() const { return m_Drawing; }

		private:
			bool m_Drawing;
			int m_Column;
			double m_Y;
		};
	}
}

#endif
