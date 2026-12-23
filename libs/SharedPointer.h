// SPDX-License-Identifier: GPL-2.0-or-later
#ifndef SPIRAL_SHARED_POINTER_H
#define SPIRAL_SHARED_POINTER_H

#include <memory>
#if __cplusplus < 201103L && defined(__GLIBCXX__)
#include <tr1/memory>
#endif

namespace SSMCompat
{
#if __cplusplus < 201103L && defined(__GLIBCXX__)
	using std::tr1::shared_ptr;
#else
	using std::shared_ptr;
#endif
}

#endif
