#include "BluetoothFix.h"

#include <SDL3/SDL.h>

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <map>

namespace
{
	const char* const ConfigFile = "/etc/bluetooth/main.conf";

	// Runs as root. $1 = the settings file, $2 = "restart" to restart Bluetooth afterwards.
	// Keeps a copy of the original file, then puts our four lines under [LE], replacing any earlier ones.
	const char* const Script = R"SH(set -e
F="$1"
mkdir -p "$(dirname "$F")"
touch "$F"
[ -e "$F.joyconhub-backup" ] || cp -p "$F" "$F.joyconhub-backup"
awk '
/^[[:space:]]*(MinConnectionInterval|MaxConnectionInterval|ConnectionLatency|ConnectionSupervisionTimeout)[[:space:]]*=/ { next }
{ print }
/^[[:space:]]*\[LE\][[:space:]]*$/ && !done { print "MinConnectionInterval=6\nMaxConnectionInterval=6\nConnectionLatency=0\nConnectionSupervisionTimeout=300"; done = 1 }
END { if (!done) print "\n[LE]\nMinConnectionInterval=6\nMaxConnectionInterval=6\nConnectionLatency=0\nConnectionSupervisionTimeout=300" }
' "$F" > "$F.joyconhub-new"
cat "$F.joyconhub-new" > "$F"
rm -f "$F.joyconhub-new"
if [ "$2" = restart ]; then systemctl restart bluetooth; fi
)SH";

	std::string Trim(const std::string& Text)
	{
		const size_t First = Text.find_first_not_of(" \t\r");
		const size_t Last = Text.find_last_not_of(" \t\r");
		return First == std::string::npos ? "" : Text.substr(First, Last - First + 1);
	}
}

BluetoothFix::BluetoothFix()
{
	Read();
}

BluetoothFix::~BluetoothFix()
{
	if (Process)
	{
		SDL_DestroyProcess(Process); // lets it finish on its own
	}
}

void BluetoothFix::Read()
{
	// Values under [LE], in units of 1.25 ms (interval) and 10 ms (timeout).
	std::map<std::string, int> Values;
	std::string Section;
	std::string Line;
	for (std::ifstream In(ConfigFile); std::getline(In, Line);)
	{
		Line = Trim(Line);
		if (!Line.empty() && Line[0] == '[')
		{
			Section = Line;
		}
		else if (Section == "[LE]" && !Line.empty() && Line[0] != '#' && Line.find('=') != std::string::npos)
		{
			const size_t Equals = Line.find('=');
			Values[Trim(Line.substr(0, Equals))] = std::atoi(Line.substr(Equals + 1).c_str());
		}
	}

	auto Get = [&](const char* Name, int Default) { auto It = Values.find(Name); return It == Values.end() ? Default : It->second; };
	const int MaxInterval = Get("MaxConnectionInterval", 40);
	const int Timeout = Get("ConnectionSupervisionTimeout", 42);
	bApplied = MaxInterval <= 12 && Timeout >= 200;

	char Text[160];
	std::snprintf(Text, sizeof(Text), "Bluetooth connection: every %.1f ms, gives up after %.2f s (%s)",
		MaxInterval * 1.25, Timeout / 100.0, bApplied ? "good for Joy-Con 2" : "too strict for Joy-Con 2");
	Status = Text;
}

void BluetoothFix::Apply()
{
	if (Process)
	{
		return;
	}
	// pkexec shows the system's own password window.
	const char* Args[] = { "pkexec", "/bin/sh", "-c", Script, "sh", ConfigFile, "restart", nullptr };
	Process = SDL_CreateProcess(Args, false);
	if (!Process)
	{
		Status = "Couldn't ask for the password (pkexec is missing). See README.txt to change the settings by hand.";
	}
}

void BluetoothFix::Update()
{
	int ExitCode = 0;
	if (!Process || !SDL_WaitProcess(Process, false, &ExitCode))
	{
		return;
	}
	SDL_DestroyProcess(Process);
	Process = nullptr;

	Read();
	if (ExitCode == 126 || ExitCode == 127)
	{
		Status = "Nothing changed: the password window was closed or the password was wrong.";
	}
	else if (ExitCode != 0)
	{
		Status = "Changing the settings failed (error " + std::to_string(ExitCode) + "). See README.txt to do it by hand.";
	}
	else if (bApplied)
	{
		Status += ". Hold SYNC on your Joy-Con 2 to connect again.";
	}
}
