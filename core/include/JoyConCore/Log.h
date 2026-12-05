// JoyConCore - tells the app what happens behind the scenes, for problem reports.
#pragma once

#include <chrono>
#include <functional>
#include <string>

namespace JoyConCore
{
	// Called from several threads, but never from two at once. Pass nullptr to stop.
	void SetLogSink(std::function<void(const std::string&)> Sink);

	// Does nothing without a sink.
	void LogEvent(const std::string& Line);

	// Notes a pause in a controller's input, if it's long enough to matter.
	void LogGap(const std::string& Controller, std::chrono::steady_clock::duration Gap);
}
