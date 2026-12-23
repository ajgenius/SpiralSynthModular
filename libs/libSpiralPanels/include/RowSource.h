// SPDX-License-Identifier: GPL-2.0-or-later
/*  SpiralSynthModular
 *  Copyright (C) 2026 ajgenius
 *
 *  This program is free software; you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation; either version 2 of the License, or
 *  (at your option) any later version.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program; if not, write to the Free Software
 *  Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
 */
#ifndef SPIRAL_DATA_ROW_SOURCE_H
#define SPIRAL_DATA_ROW_SOURCE_H
#include "DataSource.h"

namespace Spiral
{
	namespace Data
	{
		class TableFeed
		{
		public:
			virtual ~TableFeed() {}
			virtual bool Cells(std::vector<double> &out) const = 0;
		};

		class RowSource: public DataSource, public DataObserver
		{
		public:
			explicit RowSource(DataSource *flat, long first = 0);
			virtual ~RowSource();

			int AddField(const std::string &base);

			std::string MissingField() const;

			void TableFrom(TableFeed *feed, const std::vector<std::string> &columns);
			void TableFrom(TableFeed *feed, int columns);

			void SetCount(long rows);
			bool CountFrom(const std::string &field);

			std::string CountKey() const;
			std::string CellKey(long row, int field) const;

			bool PositionFrom(const std::string &field);

			bool GetAt(long row, int field, ControlValue &out) const;
			bool SetAt(long row, int field, const ControlValue &value);

			bool Poll();
			unsigned long TableRevision() const
			{
				return table ? revision : 0;
			}

			virtual int FieldCount() const;
			virtual const DataField &Field(int index) const;
			virtual bool Get(int field, ControlValue &out) const;
			virtual bool Set(int field, const ControlValue &value);
			virtual long Count() const;
			virtual long Position() const;
			virtual bool Seek(long row);

			virtual void DataChanged(DataSource &source, int field);
			virtual void DataSourceDestroyed(DataSource &source);

		private:
			DataSource *flat;
			long first;
			std::vector<DataField> fields;
			long fixedCount;
			int countField, positionField;
			long position;
			long seenPosition, seenCount;
			TableFeed *table;
			int columns;
			unsigned long revision;
			std::vector<double> cells;

			std::string FlatKey(long row, int field) const;
			int FlatField(long row, int field) const;
			long Present(long limit) const;

			RowSource(const RowSource &);
			RowSource &operator=(const RowSource &);
		};
	}
}

#endif
