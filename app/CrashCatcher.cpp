// The app is broken by the time this code runs, so it only uses the simplest system calls.
// Windows lists places in the program, like "JoyConHub.exe+1A2B". JoyConHub.pdb from the same release turns
// them into function names.
#include "CrashCatcher.h"

#include <atomic>
#include <csignal>
#include <cstring>
#include <exception>
#include <initializer_list>

#ifdef _WIN32
#include <io.h>
#include <windows.h>
#else
#include <execinfo.h>
#include <unistd.h>
#endif

namespace
{
	std::atomic<int> CrashFile{ -1 };
	std::atomic<bool> bCrashed{ false };

	void Print(const char* Text)
	{
#ifdef _WIN32
		_write(CrashFile, Text, static_cast<unsigned>(std::strlen(Text)));
#else
		if (write(CrashFile, Text, std::strlen(Text)) < 0) {} // nothing left to do about it
#endif
	}

	void PrintStack()
	{
		void* Stack[48];
#ifdef _WIN32
		const int Count = CaptureStackBackTrace(0, 48, Stack, nullptr);
		for (int Index = 0; Index < Count; ++Index)
		{
			HMODULE Module = nullptr;
			char Path[MAX_PATH] = "?";
			GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
				static_cast<const char*>(Stack[Index]), &Module);
			GetModuleFileNameA(Module, Path, MAX_PATH);
			const char* Name = std::strrchr(Path, '\\');
			char Line[MAX_PATH + 40];
			std::snprintf(Line, sizeof(Line), "  %s+%llX\n", Name ? Name + 1 : Path,
				static_cast<unsigned long long>(static_cast<char*>(Stack[Index]) - reinterpret_cast<char*>(Module)));
			Print(Line);
		}
#else
		backtrace_symbols_fd(Stack, backtrace(Stack, 48), CrashFile);
#endif
	}

	void Report(const char* What)
	{
		if (CrashFile < 0 || bCrashed.exchange(true))
		{
			return;
		}
		Print("\n*** THE APP CRASHED: ");
		Print(What);
		Print("\n");
		PrintStack();
	}

	void OnSignal(int Signal)
	{
		const char* What = Signal == SIGABRT ? "it gave up" : Signal == SIGSEGV ? "bad memory access"
			: Signal == SIGFPE ? "bad calculation" : "bad instruction";
		if (Signal == SIGABRT && std::current_exception())
		{
			// An error nobody handled. This isn't a real crash yet, so reading its text is safe.
			try
			{
				std::rethrow_exception(std::current_exception());
			}
			catch (const std::exception& Error)
			{
				Report(Error.what());
			}
			catch (...) {}
		}
		Report(What);
		std::signal(Signal, SIG_DFL);
		std::raise(Signal);
	}

#ifdef _WIN32
	LONG WINAPI OnException(EXCEPTION_POINTERS* Info)
	{
		char What[64];
		std::snprintf(What, sizeof(What), "error %08lX", Info->ExceptionRecord->ExceptionCode);
		Report(What);
		return EXCEPTION_CONTINUE_SEARCH;
	}
#endif
}

void SetCrashFile(std::FILE* File)
{
#ifdef _WIN32
	CrashFile = File ? _fileno(File) : -1;
	SetUnhandledExceptionFilter(OnException);
	std::signal(SIGABRT, OnSignal);
#else
	CrashFile = File ? fileno(File) : -1;
	void* Warmup[1];
	backtrace(Warmup, 1); // loads what it needs now, because that may not work during a crash
	for (const int Signal : { SIGABRT, SIGSEGV, SIGBUS, SIGFPE, SIGILL })
	{
		std::signal(Signal, OnSignal);
	}
#endif
}
