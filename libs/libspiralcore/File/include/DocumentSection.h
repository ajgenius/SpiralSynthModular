// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_DOCUMENT_SECTION_H
#define SPIRAL_DOCUMENT_SECTION_H
#include <string>
#include <vector>

namespace Spiral
{
	namespace File
	{
		struct Credit
		{
			std::string Name;
			std::string Role;
		};

		struct RightsSection
		{
			std::string Copyright;
			std::string License;
			bool BundleText;
			std::string LicenseFile;
			RightsSection() : BundleText(false) {}
			bool Empty() const
			{
				return Copyright.empty() && License.empty()
					&& !BundleText && LicenseFile.empty();
			}
		};

		struct DocumentSection
		{
			std::string Title;
			std::string Description;
			std::string SavedBy;
			std::string CreatedAt;
			std::string SavedAt;
			std::vector<Credit> Credits;
			RightsSection Rights;

			void Inherit(const DocumentSection &parent)
			{
				if (Title.empty())
					Title = parent.Title;
				if (Description.empty())
					Description = parent.Description;
				if (SavedBy.empty())
					SavedBy = parent.SavedBy;
				if (CreatedAt.empty())
					CreatedAt = parent.CreatedAt;
				if (SavedAt.empty())
					SavedAt = parent.SavedAt;
				if (Credits.empty())
					Credits = parent.Credits;
				if (Rights.Copyright.empty())
					Rights.Copyright = parent.Rights.Copyright;
				if (Rights.License.empty())
				{
					Rights.License = parent.Rights.License;
					if (Rights.LicenseFile.empty())
					{
						Rights.LicenseFile = parent.Rights.LicenseFile;
						Rights.BundleText = Rights.BundleText || parent.Rights.BundleText;
					}
				}
			}

			bool Empty() const
			{
				return Title.empty() && Description.empty()
					&& SavedBy.empty() && CreatedAt.empty()
					&& SavedAt.empty() && Credits.empty()
					&& Rights.Empty();
			}
		};

	}
}
#endif
