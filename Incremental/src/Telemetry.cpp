#include "Telemetry.h"
#include "Options.h"
#include <nlohmann/json.hpp>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <limits>
#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <psapi.h>
#else
#include <unistd.h>
#endif

namespace GB::Incremental
{
	namespace fs = std::filesystem;
	using json = nlohmann::json;

	namespace
	{
		constexpr const char* kNames[kStats] = {
#define GB_STAT(id, name) name,
			GB_TELEMETRY_STATS(GB_STAT)
#undef GB_STAT
		};
		constexpr size_t kPatience = 8;                    // frames a frame waits for its GPU times
		constexpr size_t kMostFrameBytes = 80u << 20;      // of frames.csv: some hours; the rest of the files go on
		const float kUnknown = std::numeric_limits<float>::quiet_NaN();

		void Cell(std::string& out, float v)
		{
			out += ',';
			if (!std::isfinite(v)) return;
			char text[32];
			std::snprintf(text, sizeof(text), std::fabs(v) >= 1000.0f ? "%.0f" : std::fabs(v) >= 100.0f ? "%.1f" : "%.3f", static_cast<double>(v));
			out += text;
		}

		std::string Quoted(const std::string& s)
		{
			if (s.find_first_of(",\"\r\n") == std::string::npos) return s;
			std::string out = "\"";
			for (const char c : s) { if (c == '"') out += '"'; out += c == '\n' || c == '\r' ? ' ' : c; }
			return out + "\"";
		}

		std::string Seconds(double t)
		{
			char text[32];
			std::snprintf(text, sizeof(text), "%.3f", t);
			return text;
		}

		float Share(std::vector<float>& sorted, float share)   // the value that share of them do not pass
		{
			if (sorted.empty()) return kUnknown;
			return sorted[std::min(static_cast<size_t>(share * static_cast<float>(sorted.size())), sorted.size() - 1)];
		}

		void Join(std::string& all, const std::string& one)
		{
			if (one.empty()) return;
			if (!all.empty()) all += '+';
			all += one;
		}
	}

	const char* StatName(Stat s) { return kNames[std::clamp(static_cast<int>(s), 0, kStats - 1)]; }

	TelemetryFrame::TelemetryFrame() { Of.fill(kUnknown); }

	bool Telemetry::Start(const std::string& folder, const std::string& session, std::string* error)
	{
		Stop();
		std::error_code ec;
		fs::create_directories(folder, ec);
		constexpr const char* names[kFiles] = { "frames.csv", "seconds.csv", "slow.csv", "events.csv", "log.txt" };
		bool good = !ec;
		for (int i = 0; i < kFiles && good; ++i)
		{
			m_Files[static_cast<size_t>(i)].open(fs::path(folder) / names[i], std::ios::binary | std::ios::trunc);
			good = m_Files[static_cast<size_t>(i)].good();
		}
		if (good)
		{
			std::ofstream about(fs::path(folder) / "session.json", std::ios::binary | std::ios::trunc);
			about << session << '\n';
			good = about.good();
		}
		if (!good)
		{
			for (std::ofstream& f : m_Files) { f.close(); f.clear(); }
			if (error) *error = "the folder of the measures cannot be written";
			return false;
		}
		m_Folder = folder;
		m_Waiting.clear();
		m_Second.clear();
		m_Causes.clear();
		m_CausesBefore.clear();
		m_RecentCount = 0;
		m_FrameBytes = 0;
		m_Now = 0.0;
		m_Last = {};
		m_Leave = false;
		for (std::string& t : m_Text) t.clear();
		std::string columns;
		for (const char* name : kNames) { columns += ','; columns += name; }
		m_On = true;
		Put(kFrames, "t,frame,cpu,swap,gpu\n");
		Put(kSeconds, "t,place,variant,frames,fps,p50,p95,worst" + columns + "\n");
		Put(kSlow, "t,place,variant,usual,causes" + columns + "\n");
		Put(kEvents, "t,what,detail\n");
		m_Writer = std::thread([this] { Work(); });
		return true;
	}

	void Telemetry::Stop()
	{
		if (!m_On) return;
		Flush();
		{
			std::lock_guard<std::mutex> hold(m_Lock);
			m_On = false;
			m_Leave = true;
		}
		m_Wake.notify_one();
		m_Writer.join();
		for (std::ofstream& f : m_Files) { f.close(); f.clear(); }
	}

	void Telemetry::Push(TelemetryFrame frame)
	{
		if (!m_On) return;
		m_Now = std::max(m_Now, frame.Time);
		frame.Causes = m_Causes;
		Join(frame.Causes, m_CausesBefore);   // (what a frame leaves to do is often paid in the next)
		m_CausesBefore = std::move(m_Causes);
		m_Causes.clear();
		m_Waiting.push_back(std::move(frame));
		while (m_Waiting.size() > kPatience) { Done(m_Waiting.front()); m_Waiting.pop_front(); }
	}

	void Telemetry::Gpu(uint64_t id, const std::vector<std::pair<Stat, float>>& times)
	{
		for (TelemetryFrame& f : m_Waiting)
			if (f.Id == id) for (const auto& [stat, ms] : times) f[stat] = ms;
	}

	void Telemetry::Event(const std::string& what, const std::string& detail)
	{
		if (!m_On) return;
		if (("+" + m_Causes + "+").find("+" + what + "+") == std::string::npos) Join(m_Causes, what);
		Put(kEvents, Seconds(m_Now) + ',' + Quoted(what) + ',' + Quoted(detail) + '\n');
	}

	void Telemetry::Line(const std::string& text) { Put(kLog, Anonymous(text) + '\n'); }

	void Telemetry::Flush()
	{
		while (!m_Waiting.empty()) { Done(m_Waiting.front()); m_Waiting.pop_front(); }
		CloseSecond();
	}

	void Telemetry::Drop()
	{
		CloseSecond();
		m_Waiting.clear();
		m_RecentCount = 0;
		m_Causes.clear();
		m_CausesBefore.clear();
	}

	void Telemetry::Done(TelemetryFrame& f)
	{
		const float whole = f[Stat::Whole], swap = f[Stat::Swap];
		if (m_FrameBytes < kMostFrameBytes)
		{
			std::string row = Seconds(f.Time);
			Cell(row, whole);
			Cell(row, whole - swap);
			Cell(row, swap);
			Cell(row, f[Stat::Gpu]);
			row += '\n';
			m_FrameBytes += row.size();
			Put(kFrames, std::move(row));
		}
		if (std::isfinite(whole))
		{
			// a frame much longer than the usual ones just before it
			const size_t have = std::min(m_RecentCount, m_Recent.size());
			if (have >= 30)
			{
				std::array<float, 90> sorted = m_Recent;
				const auto middle = sorted.begin() + static_cast<std::ptrdiff_t>(have / 2);
				std::nth_element(sorted.begin(), middle, sorted.begin() + static_cast<std::ptrdiff_t>(have));
				if (whole > 1.8f * *middle && whole > *middle + 6.0f)
				{
					++m_Last.Slow;
					std::string row = Seconds(f.Time) + ',' + Quoted(f.Place) + ',' + Quoted(f.Variant);
					Cell(row, *middle);
					row += ',' + Quoted(f.Causes);
					for (const float v : f.Of) Cell(row, v);
					Put(kSlow, row + '\n');
				}
			}
			m_Recent[m_RecentCount++ % m_Recent.size()] = whole;
		}
		++m_Last.Frames;
		if (!m_Second.empty())
		{
			const TelemetryFrame& first = m_Second.front();
			if (std::floor(first.Time) != std::floor(f.Time) || first.Place != f.Place || first.Variant != f.Variant) CloseSecond();
		}
		m_Second.push_back(f);
	}

	void Telemetry::CloseSecond()
	{
		if (m_Second.empty()) return;
		std::vector<float> whole;
		float sum = 0.0f;
		for (const TelemetryFrame& f : m_Second) if (std::isfinite(f[Stat::Whole])) { whole.push_back(f[Stat::Whole]); sum += whole.back(); }
		std::sort(whole.begin(), whole.end());
		const TelemetryFrame& first = m_Second.front();
		std::array<float, kStats> mean{};
		for (size_t i = 0; i < mean.size(); ++i)
		{
			float total = 0.0f;
			int n = 0;
			for (const TelemetryFrame& f : m_Second) if (std::isfinite(f.Of[i])) { total += f.Of[i]; ++n; }
			mean[i] = n > 0 ? total / static_cast<float>(n) : kUnknown;
		}
		const float fps = sum > 0.0f ? 1000.0f * static_cast<float>(whole.size()) / sum : kUnknown;
		std::string row = Seconds(first.Time) + ',' + Quoted(first.Place) + ',' + Quoted(first.Variant) + ',' + std::to_string(m_Second.size());
		Cell(row, fps);
		Cell(row, Share(whole, 0.5f));
		Cell(row, Share(whole, 0.95f));
		Cell(row, whole.empty() ? kUnknown : whole.back());
		for (const float v : mean) Cell(row, v);
		Put(kSeconds, row + '\n');
		const auto of = [&](Stat s) { const float v = mean[static_cast<size_t>(s)]; return std::isfinite(v) ? v : 0.0f; };
		m_Last.Fps = std::isfinite(fps) ? fps : 0.0f;
		m_Last.Frame = of(Stat::Whole);
		m_Last.Cpu = of(Stat::Whole) - of(Stat::Swap);
		m_Last.Gpu = of(Stat::Gpu) + of(Stat::GpuInterface);
		m_Second.clear();
	}

	void Telemetry::Put(File file, std::string text)
	{
		std::lock_guard<std::mutex> hold(m_Lock);
		if (m_On) m_Text[static_cast<size_t>(file)] += text;
	}

	void Telemetry::Work()
	{
		std::array<std::string, kFiles> now;
		for (bool leave = false; !leave;)
		{
			{
				std::unique_lock<std::mutex> hold(m_Lock);
				m_Wake.wait_for(hold, std::chrono::seconds(1), [this] { return m_Leave; });
				leave = m_Leave;
				now.swap(m_Text);
			}
			// (every second and to the disk's door: a game that breaks leaves what it had measured)
			for (size_t i = 0; i < now.size(); ++i)
				if (!now[i].empty())
				{
					m_Files[i].write(now[i].data(), static_cast<std::streamsize>(now[i].size()));
					m_Files[i].flush();
					now[i].clear();
				}
		}
	}

	Computer ThisComputer()
	{
		Computer c;
		c.Threads = std::thread::hardware_concurrency();
#ifdef _WIN32
		c.System = "Windows";
		char name[128] = {};
		DWORD bytes = sizeof(name) - 1;
		if (RegGetValueA(HKEY_LOCAL_MACHINE, "HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", "ProcessorNameString", RRF_RT_REG_SZ, nullptr, name, &bytes) == ERROR_SUCCESS) c.Cpu = name;
		bytes = sizeof(name) - 1;
		if (RegGetValueA(HKEY_LOCAL_MACHINE, "SOFTWARE\\Microsoft\\Windows NT\\CurrentVersion", "CurrentBuildNumber", RRF_RT_REG_SZ, nullptr, name, &bytes) == ERROR_SUCCESS) c.System += std::string(" build ") + name;
		MEMORYSTATUSEX memory{};
		memory.dwLength = sizeof(memory);
		if (GlobalMemoryStatusEx(&memory)) c.MemoryMB = static_cast<uint32_t>(memory.ullTotalPhys >> 20);
#else
		c.System = "Linux";
		std::ifstream info("/proc/cpuinfo");
		for (std::string line; std::getline(info, line);)
			if (line.rfind("model name", 0) == 0) { if (const size_t at = line.find(": "); at != std::string::npos) c.Cpu = line.substr(at + 2); break; }
		c.MemoryMB = static_cast<uint32_t>((static_cast<uint64_t>(sysconf(_SC_PHYS_PAGES)) * static_cast<uint64_t>(sysconf(_SC_PAGE_SIZE))) >> 20);
#endif
		while (!c.Cpu.empty() && c.Cpu.back() == ' ') c.Cpu.pop_back();
		return c;
	}

	float ProcessMemoryMB()
	{
#ifdef _WIN32
		PROCESS_MEMORY_COUNTERS counters{};
		if (!K32GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof(counters))) return 0.0f;
		return static_cast<float>(static_cast<double>(counters.WorkingSetSize) / 1048576.0);
#else
		std::ifstream file("/proc/self/statm");
		double all = 0.0, here = 0.0;
		file >> all >> here;
		return static_cast<float>(here * static_cast<double>(sysconf(_SC_PAGE_SIZE)) / 1048576.0);
#endif
	}

	std::string Anonymous(std::string text)
	{
#ifdef _WIN32
#pragma warning(suppress : 4996)
		const char* found = std::getenv("USERPROFILE");
#else
		const char* found = std::getenv("HOME");
#endif
		const std::string home = found ? found : "";
		if (home.size() < 4) return text;
		std::string other = home;
		std::replace(other.begin(), other.end(), '\\', '/');
		for (const std::string& one : { home, other })
			for (size_t at = 0; (at = text.find(one, at)) != std::string::npos;) text.replace(at, one.size(), "~");
		return text;
	}

	std::string TelemetryFolder(bool tour)
	{
		const std::time_t now = std::time(nullptr);
		std::tm local{};
#ifdef _WIN32
		localtime_s(&local, &now);
#else
		localtime_r(&now, &local);
#endif
		char name[48];
		std::strftime(name, sizeof(name), "%Y-%m-%d_%H-%M-%S", &local);
		return (fs::path(UserDataDir()) / "telemetry" / (std::string(name) + (tour ? "_tour" : ""))).string();
	}

	std::string PictureJson(const Settings& s)
	{
		return json{ { "picture", PictureOf(s) }, { "renderScale", s.RenderScale }, { "samples", s.Samples }, { "shadowSize", s.ShadowSize }, { "lanternShadows", s.LanternShadows },
			{ "skyShade", s.SkyShade }, { "sunShafts", s.SunShafts }, { "relief", s.Relief }, { "grass", s.GrassQuality.empty() ? "medium" : s.GrassQuality }, { "fov", s.Fov },
			{ "vsync", s.VSync }, { "fullscreen", s.Fullscreen }, { "hud", s.Hud } }.dump();
	}

	std::string Tour::Load(const std::string& file)
	{
		std::ifstream in(file, std::ios::binary);
		if (!in) return "bench.json is not there";
		try
		{
			const json root = json::parse(in);
			State = root.value("state", "");
			Settle = root.value("settle", Settle);
			Measure = root.value("measure", Measure);
			for (const json& v : root.at("views"))
			{
				View view;
				view.Id = v.at("id").get<std::string>();
				view.Hour = v.value("hour", view.Hour);
				const auto eye = v.at("from").get<std::array<float, 3>>(), to = v.at("to").get<std::array<float, 3>>();   // plan x, height, plan y
				const float dx = to[0] - eye[0], dz = eye[2] - to[2], turn = 57.29578f;
				view.Camera = { eye[0], eye[1], -eye[2], std::atan2(-dx, -dz) * turn, std::atan2(to[1] - eye[1], std::hypot(dx, dz)) * turn };
				Views.push_back(view);
			}
			for (const json& v : root.at("variants"))
			{
				Variant variant;
				variant.Id = v.at("id").get<std::string>();
				Settings& s = variant.Picture;
				SetPicture(s, v.value("picture", "high"));
				s.VSync = false;
				const json changes = v.value("set", json::object());   // (kept: items() only looks at it)
				for (const auto& [key, value] : changes.items())
				{
					if (key == "samples") s.Samples = value.get<int>();
					else if (key == "shadowSize") s.ShadowSize = value.get<int>();
					else if (key == "lanternShadows") s.LanternShadows = value.get<bool>();
					else if (key == "skyShade") s.SkyShade = value.get<bool>();
					else if (key == "sunShafts") s.SunShafts = value.get<bool>();
					else if (key == "relief") s.Relief = value.get<bool>();
					else if (key == "renderScale") s.RenderScale = value.get<float>();
					else if (key == "grass") s.GrassQuality = value.get<std::string>();
					else return "bench.json: " + variant.Id + " changes \"" + key + "\", which is no part of the picture";
				}
				Variants.push_back(variant);
			}
		}
		catch (const json::exception& e) { return std::string("bench.json: ") + e.what(); }
		return Views.empty() || Variants.empty() ? "bench.json has no views or no variants" : "";
	}
}
