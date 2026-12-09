#include "Cafe/HW/Latte/Core/LattePerfLog.h"
#include "config/ActiveSettings.h"

#include <fstream>
#include <mutex>
#include <unordered_map>

namespace PerfLog
{
	// experiment knobs: "key=value" lines in <user data>/perf/tuning.txt, read once per process
	sint64 Tunable(std::string_view key, sint64 defaultValue)
	{
		static std::once_flag s_once;
		static std::unordered_map<std::string, sint64> s_values;
		std::call_once(s_once, [] {
			std::ifstream file(ActiveSettings::GetUserDataPath("perf/tuning.txt"));
			std::string line;
			while (std::getline(file, line))
			{
				const size_t eq = line.find('=');
				if (eq == std::string::npos || line.empty() || line[0] == '#')
					continue;
				std::string name = line.substr(0, eq);
				while (!name.empty() && (name.back() == ' ' || name.back() == '\t'))
					name.pop_back();
				size_t start = 0;
				while (start < name.size() && (name[start] == ' ' || name[start] == '\t'))
					start++;
				name.erase(0, start);
				if (name.empty() || name[0] == '#')
					continue;
				try
				{
					s_values[name] = std::stoll(line.substr(eq + 1));
				}
				catch (...)
				{
				}
			}
			for (auto& [k, v] : s_values)
				cemuLog_log(LogType::Force, "PerfLog: tuning {}={}", k, v);
		});
		auto it = s_values.find(std::string(key));
		return it != s_values.end() ? it->second : defaultValue;
	}
}
