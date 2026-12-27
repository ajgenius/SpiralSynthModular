// SPDX-License-Identifier: GPL-2.0-or-later
#include "AtomicClock.h"
#include <windows.h>
#include <cmath>
#include <limits>

namespace
{
	class WinAtomicClock : public AtomicClock
	{
	public:
		virtual const char *Name() const { return "system"; }
		virtual double Now() const
		{
			LARGE_INTEGER counter, frequency;
			QueryPerformanceCounter(&counter);
			QueryPerformanceFrequency(&frequency);
			return double(counter.QuadPart) / double(frequency.QuadPart);
		}
	};
}

// Never destroyed, because device threads can outlast static objects.
const AtomicClock &AtomicClock::Platform()
{
	static const AtomicClock *clock = new WinAtomicClock;
	return *clock;
}

AtomicClock::Waiter::Waiter() : m_Timer(NULL)
{
	typedef HANDLE (WINAPI *CreateTimer)(LPSECURITY_ATTRIBUTES, LPCWSTR, DWORD, DWORD);
	CreateTimer createTimer = reinterpret_cast<CreateTimer>(reinterpret_cast<void (*)()>(
		GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "CreateWaitableTimerExW")));
	if (createTimer)
		m_Timer = createTimer(NULL, NULL, 0x00000002, TIMER_MODIFY_STATE | SYNCHRONIZE);

	if (!m_Timer)
		m_Timer = CreateWaitableTimerW(NULL, FALSE, NULL);
}

AtomicClock::Waiter::~Waiter()
{
	if (m_Timer)
		CloseHandle(m_Timer);
}

bool AtomicClock::Waiter::Until(double deadline)
{
	for (;;)
	{
		const double remaining = deadline - Platform().Now();
		if (remaining <= 0)
			return true;

		const double units = std::ceil(remaining * 1e7);
		if (!(units < double(std::numeric_limits<LONGLONG>::max())))
			return false;

		LARGE_INTEGER due;
		due.QuadPart = -static_cast<LONGLONG>(units);
		if (!m_Timer || !SetWaitableTimer(m_Timer, &due, 0, NULL, NULL, FALSE)
		    || WaitForSingleObject(m_Timer, INFINITE) != WAIT_OBJECT_0)
			return false;
	}
}
