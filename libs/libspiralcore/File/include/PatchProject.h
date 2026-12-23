// SPDX-License-Identifier: GPL-2.0-or-later
// Spiral::File::Project — the bare tip of an SSM project.
//
// Two parts: patch.spiral.legacy.ssm and patch.spiral.legacy.ssm_files/.
// The patch keeps its own version header. Opening a package reads those
// bytes and the existing loader streams them in. No patch JSON, no
// schema, no property stack. Draft, not ABI stable.
#ifndef SPIRAL_FILE_PROJECT_H
#define SPIRAL_FILE_PROJECT_H

#include "Project.h"
#include "DocumentSection.h"
#include "SourcePart.h"

#include <string>
#include <vector>

namespace Spiral
{
	namespace Core
	{
		class PatchDescription;
	}

	namespace File
	{
		class Project : private Spumoni::Package::Application, public Spumoni::Project
		// What a project says about itself. Spumoni keeps the metadata
		// file's text opaque because only this handler knows its shape,
		// so the shape lives here, beside the code that writes it.
			// When set, a save writes the full licence text into the
			// package (licenses/LICENSE.txt beside the patch) and records
			// that path here. The identifier above stays the short name.
			// Who saved it and when, as the file recorded them. Written by
			// the save path, not stated by hand.
			// Nothing claimed: the project says nothing about itself, so
			// there is no document to show rather than an empty one.
		{
		public:
			explicit Project(const std::string &path);
			virtual ~Project();

			const Spumoni::SourcePart &Source() const { return *m_Source; }
			Spumoni::SourcePart &Source() { return *m_Source; }

			const Spumoni::SourcePart &Patch() const { return *m_Patch; }
			Spumoni::SourcePart &Patch() { return *m_Patch; }
			const Spumoni::SourcePart &Schema() const { return *m_Schema; }
			bool HasPatch() const
			{
				return m_Patch && !m_Patch->Empty();
			}

			// The document as the file states it, read back out of the
			// metadata text the load kept. Empty for a project that claims
			// nothing, and for anything that is not a package at all.
			DocumentSection GetDocument() const;
			static DocumentSection ReadDocument(const Spumoni::JSON &root);
			static void WriteDocument(Spumoni::JSON &root, const DocumentSection &document);

			void IncludeLicenses(const Project &other)
			{
				m_Licenses.insert(other.m_Licenses.begin(), other.m_Licenses.end());
			}

			// Replace what the project says about itself. Keys that are
			// not the document's (anything a newer envelope added) are
			// kept as they were; a field left empty is dropped rather
			// than written blank. When the rights ask for the licence
			// text and this build has it, LicenseFile names where the
			// next save will put it.
			void SetDocument(const DocumentSection &document);

			bool ReadBranchContents(const std::string &path, std::string &error);
			bool ResolveSamples(Core::PatchDescription &patch, std::string &error);
			bool SetSamplePatch(Core::PatchDescription &patch, std::string &error);
			// A fresh directory for the plugins to populate on save; cleared each
			// time so removed samples cannot survive in a replacement branch.
			bool BeginSidecars(std::string &error);
			std::string SidecarDirectory() const;

			// Extension (.ssmp, .tar, a directory) or a manifest inside.
			static bool PathLooksLikePackage(const std::string &path);

		protected:
			virtual bool HasContent() const
			{
				return (m_Source && !m_Source->Empty()) || HasPatch();
			}

			virtual void OnReset();
			virtual bool PrepareWorkspace(Spumoni::Folder &, Spumoni::Identity &, const std::string &, std::string &);
			virtual bool PrepareSave(Spumoni::Identity &, Spumoni::ObjectBytes &, bool, std::string &);
			virtual bool PrepareNewBranch(const Spumoni::Identity &, Spumoni::ObjectBytes &,
				Spumoni::ObjectBytes &, std::string &);
			virtual bool PrepareReplace(Spumoni::Folder &, const std::string &,
				Spumoni::Package::PreservedFiles &, std::string &);

		private:
			virtual void Describe(Spumoni::JSON &root, const Spumoni::Identity &identity) const;
			virtual bool Accept(const Spumoni::JSON &root, Spumoni::Identity &identity, std::string &error) const;
			class SidecarPart;
			Spumoni::ObjectBytes m_Licenses;
			Spumoni::SourcePart *m_Source;
			Spumoni::SourcePart *m_Patch;
			Spumoni::SourcePart *m_Schema;
			SidecarPart *m_Sidecars;
		};
	}
}

#endif
