// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPUMONI_OWNER_H
#define SPUMONI_OWNER_H

#include <memory>

namespace Spumoni
{
	template <class T> struct Owner
	{
#if __cplusplus >= 201103L
		typedef std::unique_ptr<T> Ptr;
#else
		typedef std::auto_ptr<T> Ptr;
#endif
	};
}

#endif
