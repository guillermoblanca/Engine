// What the game writes of its own cost (Telemetry.h): the files and their columns, the GPU times that come late, the slow frames and why, the
// measuring tour of bench.json, and that nothing in them says whose computer it is.
#include "Telemetry.h"
#include "IncrementalData.h"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

using namespace GB::Incremental;

namespace
{
	int failures = 0;
	void Check(bool ok, const char* what)
	{
		if (!ok) { ++failures; std::printf("FAILED: %s\n", what); }
	}

	std::vector<std::vector<std::string>> Table(const std::string& file)
	{
		std::vector<std::vector<std::string>> rows;
		std::ifstream in(file);
		for (std::string line; std::getline(in, line);)
		{
			std::vector<std::string> cells(1);
			bool quoted = false;
			for (const char c : line)
				if (c == '"') quoted = !quoted;
				else if (c == ',' && !quoted) cells.emplace_back();
				else cells.back() += c;
			rows.push_back(cells);
		}
		return rows;
	}
}

int GBTest_incremental_telemetry(int argc, char** argv)
{
	namespace fs = std::filesystem;
	const std::string folder = argc > 1 ? argv[1] : (fs::temp_directory_path() / "gb_incremental_telemetry").string();   // (with a folder: it stays, to try telemetry.py)
	Telemetry t;
	t.Event("before");   // off: nothing happens
	t.Push({});
	Check(!t.On() && t.Last().Frames == 0, "off until it is started");
	std::string error;
	Check(t.Start(folder, "{ \"format\": 1, \"kind\": \"play\", \"gpu\": \"test\", \"window\": [1920, 1080], \"settings\": {} }", &error), "started");

	// ten seconds at 16 ms, in two places; the GPU times two frames late, but for one that never comes; one long frame, by a save
	double now = 0.0;
	for (uint64_t i = 1; i <= 600; ++i)
	{
		TelemetryFrame f;
		f.Id = i;
		const float whole = i == 400 ? 70.0f : 16.0f + 0.01f * static_cast<float>(i % 7);
		f.Time = now += 0.001 * static_cast<double>(whole);
		f.Place = i <= 300 ? "cala" : "pinar, el";
		f[Stat::Whole] = whole;
		f[Stat::Swap] = 4.0f;
		f[Stat::Hour] = 18.0f;
		if (i == 399) t.Event("save");   // (paid in the frame after)
		t.Push(f);
		if (i > 2 && i != 102) t.Gpu(i - 2, { { Stat::Gpu, i - 2 <= 300 ? 10.0f : 14.0f }, { Stat::GpuPlain, 6.0f } });
	}
	t.Event("settings", "{\"grass\":\"ultra\", \"samples\":8}");
	t.Line("a line");
	Check(t.Last().Slow == 1 && t.Last().Fps > 55.0f && t.Last().Fps < 63.0f && std::fabs(t.Last().Gpu - 14.0f) < 0.01f, "the last second's numbers");
	t.Stop();
	Check(!t.On() && t.Last().Frames == 600, "all the frames counted");

	const auto frames = Table(folder + "/frames.csv"), seconds = Table(folder + "/seconds.csv"), slow = Table(folder + "/slow.csv"), events = Table(folder + "/events.csv");
	Check(frames.size() == 601 && frames[0].size() == 5 && frames[1].size() == 5, "a line of each frame");
	Check(frames.size() > 100 && frames[100][4].empty() && !frames[101][4].empty(), "a frame without its GPU time says nothing of it");
	Check(seconds.size() > 10 && seconds.size() < 15 && seconds[0].size() == static_cast<size_t>(8 + kStats), "a line of each second and place");
	size_t gpu = 0;
	for (size_t c = 0; !seconds.empty() && c < seconds[0].size(); ++c) if (seconds[0][c] == StatName(Stat::Gpu)) gpu = c;
	int counted = 0;
	for (size_t r = 1; r < seconds.size(); ++r)
	{
		Check(seconds[r].size() == seconds[0].size(), "every line with its columns");
		if (seconds[r].size() != seconds[0].size()) break;
		counted += std::atoi(seconds[r][3].c_str());
		Check(std::fabs(std::atof(seconds[r][gpu].c_str()) - (seconds[r][1] == "cala" ? 10.0 : 14.0)) < 0.01, "the mean of the GPU, in its place");
	}
	Check(counted == 600, "every frame is in a second");
	Check(slow.size() == 2 && slow[1].size() == slow[0].size() && slow[1][1] == "pinar, el" && slow[1][4] == "save", "the long frame, and the save before it");
	Check(events.size() == 3 && events[2].size() == 3 && events[1][1] == "save" && events[2][1] == "settings", "what happened");
	std::ifstream log(folder + "/log.txt");
	std::string line;
	Check(std::getline(log, line) && line == "a line", "the log");
	log.close();

	// frames dropped, a file that cannot be made
	{
		const std::string other = folder + "_drop";
		Check(t.Start(other, "{}"), "started again");
		for (uint64_t i = 1; i <= 20; ++i) { TelemetryFrame f; f.Id = i; f.Time = 0.01 * static_cast<double>(i); f[Stat::Whole] = 10.0f; t.Push(f); if (i == 15) t.Drop(); if (i == 18) t.Flush(); }
		t.Stop();
		Check(Table(other + "/frames.csv").size() == 1 + 7 + 5, "what was waiting is dropped");
		fs::remove_all(other);
		std::ofstream(other) << "a file";
		error.clear();
		Check(!t.Start(other + "/x", "{}", &error) && !error.empty() && !t.On(), "no folder: said, and off");
		fs::remove(other);
	}

	// nobody's name
	{
#ifdef _WIN32
		_putenv_s("USERPROFILE", "C:\\Users\\Alguien");
		Check(Anonymous("saved to C:\\Users\\Alguien\\x and C:/Users/Alguien/y") == "saved to ~\\x and ~/y", "the user's folder is not told");
#else
		setenv("HOME", "/home/alguien", 1);
		Check(Anonymous("saved to /home/alguien/x and /home/alguien/y") == "saved to ~/x and ~/y", "the user's folder is not told");
#endif
	}
	Check(ThisComputer().Threads > 0 && ThisComputer().MemoryMB > 0 && ProcessMemoryMB() > 1.0f, "the computer");

	// the tour
	{
		Tour tour;
		const std::string wrong = tour.Load(DefaultContentDir() + "/bench.json");
		if (!wrong.empty()) std::printf("%s\n", wrong.c_str());
		Check(wrong.empty() && tour.Views.size() >= 8 && tour.Variants.size() >= 8 && !tour.State.empty(), "bench.json");
		Check(!tour.Variants.empty() && tour.Variants.front().Id == "base" && PictureJson(tour.Variants.front().Picture) == PictureJson(tour.Variants.back().Picture), "the base first and last");
		for (size_t i = 1; i + 1 < tour.Variants.size(); ++i)
			Check(PictureJson(tour.Variants[i].Picture) != PictureJson(tour.Variants.front().Picture), "every variant changes something");
		Check(!tour.Variants.empty() && !tour.Variants.front().Picture.VSync, "without the vertical sync");
	}
	if (argc <= 1) fs::remove_all(folder);
	if (failures == 0) std::printf("incremental_telemetry: all checks passed\n");
	return failures == 0 ? 0 : 1;
}
