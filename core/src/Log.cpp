#include "JoyConCore/Log.h"

#include <mutex>
#include <utility>

namespace JoyConCore
{
	namespace
	{
		std::mutex SinkMutex;
		std::function<void(const std::string&)> CurrentSink;
	}

	void SetLogSink(std::function<void(const std::string&)> Sink)
	{
		std::lock_guard<std::mutex> Lock(SinkMutex);
		CurrentSink = std::move(Sink);
	}

	void LogEvent(const std::string& Line)
	{
		std::lock_guard<std::mutex> Lock(SinkMutex);
		if (CurrentSink)
		{
			CurrentSink(Line);
		}
	}

	void LogGap(const std::string& Controller, std::chrono::steady_clock::duration Gap)
	{
		const auto Milliseconds = std::chrono::duration_cast<std::chrono::milliseconds>(Gap).count();
		if (Milliseconds >= 100) // normal is below 50
		{
			LogEvent(Controller + ": no input for " + std::to_string(Milliseconds) + " ms");
		}
	}
}
