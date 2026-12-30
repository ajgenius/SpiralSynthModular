// SPDX-License-Identifier: GPL-2.0-or-later
#include "LevelGrid.h"
#include <algorithm>

namespace Spiral
{
	namespace Panels
	{
		LevelGrid::LevelGrid():
			m_Drawing(false),
			m_Column(-1),
			m_Y(0)
		{
		}

		bool LevelGrid::Open(int column) const
		{
			return column >= 0 && column < (int)Levels.size() && !Levels[column].Locked && !PastEnd(column);
		}

		double LevelGrid::Base(int column) const
		{
			const GridLevel &level = Levels[column];

			return level.Low < 0 && level.High > 0 ? 0 : level.Low;
		}

		double LevelGrid::LevelAt(int column, double y) const
		{
			const GridLevel &level = Levels[column];
			const double part = (y - Header) / std::max(1.0, Height - Header);

			return level.High - std::max(0.0, std::min(1.0, part)) * (level.High - level.Low);
		}

		double LevelGrid::LevelY(int column, double value) const
		{
			const GridLevel &level = Levels[column];
			const double range = level.High - level.Low;
			const double part = range > 0 ? (level.High - value) / range : 0.5;

			return Header + std::max(0.0, std::min(1.0, part)) * std::max(1.0, Height - Header);
		}

		bool LevelGrid::SetLevel(int column, double value)
		{
			if (!Open(column))
				return false;

			GridLevel &level = Levels[column];
			const double next = std::max(level.Low, std::min(level.High, value));

			if (next == level.Value)
				return false;

			level.Value = next;
			return true;
		}

		std::vector<int> LevelGrid::Begin(double x, double y)
		{
			m_Column = ColumnAt(x);
			m_Y = y;
			m_Drawing = m_Column >= 0 && y >= Header;

			return DrawTo(x, y);
		}

		std::vector<int> LevelGrid::DrawTo(double x, double y)
		{
			std::vector<int> changed;

			if (!m_Drawing)
				return changed;

			const int column = ColumnAt(std::max(Gutter, std::min(Width - 1, x)));
			const int direction = column < m_Column ? -1 : 1;

			for (int i = m_Column; i != column + direction; i += direction)
			{
				const double part = column == m_Column ? 1 : (double)(i - m_Column) / (column - m_Column);

				if (SetLevel(i, LevelAt(i, m_Y + (y - m_Y) * part)))
					changed.push_back(i);
			}

			m_Column = column;
			m_Y = y;

			return changed;
		}

		void LevelGrid::Finish()
		{
			m_Drawing = false;
		}
	}
}
