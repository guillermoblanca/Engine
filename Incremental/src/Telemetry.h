#pragma once
#include "Save.h"
#include <array>
#include <condition_variable>
#include <deque>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <vector>

// What a game costs while it is played, written to a folder to be read afterwards (Incremental/tools/telemetry.py): README "Medir el rendimiento".
// CPU only: the app gives it the numbers. Nothing in the files says whose computer it is.
namespace GB::Incremental
{
	// What is measured of a frame: the column's name in the files and what it is. Milliseconds unless its name says otherwise.
#define GB_TELEMETRY_STATS(X) \
	X(Whole, "frame") X(Events, "cpu_events") X(Update, "cpu_update") X(Prepare, "cpu_prepare") X(Render, "cpu_render") X(Interface, "cpu_interface") X(Swap, "swap") \
	X(Cull, "cpu_cull") X(ShadowSend, "cpu_shadow") X(ObjectSend, "cpu_objects") \
	X(Gpu, "gpu") X(GpuSun, "gpu_sun_shadow") X(GpuLamps, "gpu_lamp_shadow") X(GpuAirFill, "gpu_air_fill") X(GpuSky, "gpu_sky") X(GpuPlain, "gpu_plain") X(GpuFoliage, "gpu_foliage") X(GpuGround, "gpu_ground") X(GpuCrystal, "gpu_crystal") \
	X(GpuGrass, "gpu_grass") X(GpuWater, "gpu_water") X(GpuGlass, "gpu_translucent") X(GpuParticles, "gpu_particles") X(GpuResolve, "gpu_resolve") X(GpuAir, "gpu_air") \
	X(GpuShafts, "gpu_shafts") X(GpuBloom, "gpu_bloom") X(GpuCorners, "gpu_ssao") X(GpuComposite, "gpu_composite") X(GpuInterface, "gpu_interface") \
	X(Calls, "calls") X(ShadowCalls, "calls_shadow") X(SceneCalls, "calls_scene") X(GrassCalls, "calls_grass") \
	X(Triangles, "ktris") X(ShadowTriangles, "ktris_shadow") X(SceneTriangles, "ktris_scene") X(GrassTriangles, "ktris_grass") X(WaterTriangles, "ktris_water") \
	X(Objects, "objects") X(Drawn, "drawn") X(Casters, "casters") X(Redrawn, "cascades_redrawn") X(Lamps, "lights") X(Uploaded, "upload_kb") X(Particles, "particles") \
	X(Pixels, "megapixels") X(Hour, "hour") X(PlanX, "x") X(PlanY, "y") X(High, "height") X(Yaw, "yaw") X(Memory, "ram_mb") X(VideoMemory, "vram_mb") X(Evicted, "vram_evicted")

	enum class Stat : int
	{
#define GB_STAT(id, name) id,
		GB_TELEMETRY_STATS(GB_STAT)
#undef GB_STAT
		Count
	};
	constexpr int kStats = static_cast<int>(Stat::Count);
	const char* StatName(Stat s);

	struct TelemetryFrame
	{
		TelemetryFrame();                  // every number unknown (NaN: an empty cell)
		float& operator[](Stat s) { return Of[static_cast<size_t>(s)]; }
		float operator[](Stat s) const { return Of[static_cast<size_t>(s)]; }
		uint64_t Id = 0;                   // the renderer's number of it: its GPU times come some frames later (Telemetry::Gpu)
		double Time = 0.0;                 // seconds since the session began
		std::string Place, Variant;        // the zone; what the measuring tour has changed ("" while playing)
		std::string Causes;                // what happened in it (Telemetry::Event), "a+b"
		std::array<float, kStats> Of;
	};

	class Telemetry
	{
	public:
		Telemetry() = default;
		~Telemetry() { Stop(); }
		Telemetry(const Telemetry&) = delete;
		Telemetry& operator=(const Telemetry&) = delete;

		// Makes `folder` and its files; `session` is the JSON text of session.json. False and `error` when it cannot be written.
		bool Start(const std::string& folder, const std::string& session, std::string* error = nullptr);
		void Stop();                       // what is left is written; the files closed
		bool On() const { return m_On; }
		const std::string& Folder() const { return m_Folder; }

		void Push(TelemetryFrame frame);   // a whole frame, but for its GPU times
		void Gpu(uint64_t id, const std::vector<std::pair<Stat, float>>& times);
		void Event(const std::string& what, const std::string& detail = "");   // of the frame under way
		void Line(const std::string& text);   // to log.txt; from any thread
		void Flush();                      // those waiting for their GPU times are written as they are, and the second closed
		void Drop();                       // the frames not written yet are not counted: the tour moves to another view

		struct Summary { float Fps = 0.0f, Frame = 0.0f, Cpu = 0.0f, Gpu = 0.0f; uint64_t Frames = 0, Slow = 0; };
		const Summary& Last() const { return m_Last; }   // the last whole second, and the session's count

	private:
		enum File { kFrames, kSeconds, kSlow, kEvents, kLog, kFiles };
		void Done(TelemetryFrame& f);      // its GPU times are in, or will not be
		void CloseSecond();
		void Put(File file, std::string text);
		void Work();

		bool m_On = false;
		std::string m_Folder;
		std::deque<TelemetryFrame> m_Waiting;   // for their GPU times
		std::vector<TelemetryFrame> m_Second;
		std::string m_Causes, m_CausesBefore;
		std::array<float, 90> m_Recent{};       // the last frames' times, for what is usual now
		size_t m_RecentCount = 0;
		size_t m_FrameBytes = 0;
		double m_Now = 0.0;
		Summary m_Last;

		// the files are written by a thread of their own
		std::array<std::ofstream, kFiles> m_Files;
		std::thread m_Writer;
		std::mutex m_Lock;
		std::condition_variable m_Wake;
		std::array<std::string, kFiles> m_Text;
		bool m_Leave = false;
	};

	// The computer, without its name nor its owner's.
	struct Computer { std::string Cpu, System; uint32_t Threads = 0, MemoryMB = 0; };
	Computer ThisComputer();
	float ProcessMemoryMB();
	std::string Anonymous(std::string text);   // the user's own folder, wherever it is named, as "~"
	std::string TelemetryFolder(bool tour);    // <UserDataDir>/telemetry/<date and time>[_tour]

	// The measuring tour (bench.json): the same views with the picture as the game brings it, and again with one thing changed at a time.
	struct Tour
	{
		struct View { std::string Id; std::array<float, 5> Camera{}; float Hour = 18.0f; };   // world x, y, z, degrees of yaw and pitch
		struct Variant { std::string Id; Settings Picture; };
		std::string State;
		float Settle = 0.5f, Measure = 1.2f;   // seconds: not counted after a change of view, counted
		std::vector<View> Views;
		std::vector<Variant> Variants;
		std::string Load(const std::string& file);   // "" or what is wrong
	};
	std::string PictureJson(const Settings& s);      // what of the settings costs something, as JSON
}
