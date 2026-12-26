#include "GB/Platform/Application.h"
#include "GB/Log.h"
#include "GB/Renderer/Framebuffer.h"
#include <GLFW/glfw3.h>
#include <chrono>
#include <cstdio>
#include <filesystem>

namespace GB
{
	std::string LaunchOptions::GetValue(const std::string& key, const std::string& fallback) const
	{
		const std::string prefix = "--" + key + "=";
		for (const std::string& arg : Extra)
			if (arg.compare(0, prefix.size(), prefix) == 0)
				return arg.substr(prefix.size());
		return fallback;
	}

	bool LaunchOptions::HasFlag(const std::string& flag) const
	{
		for (const std::string& arg : Extra)
			if (arg == "--" + flag)
				return true;
		return false;
	}

	Application::Application(const ApplicationConfig& config) : m_Options(config.Launch)
	{
		const LaunchOptions& options = m_Options;
		m_MaxFrames = options.Frames;
		m_Screenshot = options.Screenshot;

		if (config.CreateWindow)
		{
			WindowProps props;
			props.Title = config.Title;
			props.Width = config.Width;
			props.Height = config.Height;
			props.Visible = !options.Hidden;
			props.VSync = !options.NoVSync;
			m_Window = Window::Create(props);
			m_Valid = m_Window != nullptr;
		}
	}

	Application::~Application() = default;

	void Application::Run()
	{
		if (!m_Valid)
			return;

		const LaunchOptions& options = m_Options;
		const bool recording = m_Window && !options.RecordDir.empty() && options.RecordFps > 0.0f;
		if (recording)
		{
			std::filesystem::create_directories(options.RecordDir);
			GB_CORE_INFO("Recording to '{}' at {} fps (fixed time step)", options.RecordDir, options.RecordFps);
		}

		double last = m_Window ? glfwGetTime() : 0.0;
		using Clock = std::chrono::steady_clock;
		const auto since = [](Clock::time_point a, Clock::time_point b) { return std::chrono::duration<float, std::milli>(b - a).count(); };
		Clock::time_point begun = Clock::now();
		while (m_Running)
		{
			FrameTimes times;
			float dt = 0.0f;
			if (m_Window)
			{
				m_Window->PollEvents();   // (also advances the window's input: GetInput())
				const double now = glfwGetTime();
				dt = static_cast<float>(now - last);
				last = now;
				if (recording)
					dt = 1.0f / options.RecordFps;   // deterministic, independent of render speed
				else if (options.StepFps > 0.0f)
					dt = 1.0f / options.StepFps;     // (--step=N: the same, without writing the frames)
			}

			const Clock::time_point polled = Clock::now();
			times.Events = since(begun, polled);
			OnUpdate(dt);
			const Clock::time_point updated = Clock::now();
			times.Update = since(polled, updated);
			OnRender();
			times.Render = since(updated, Clock::now());
			++m_FrameCount;

			const bool lastFrame = m_MaxFrames != 0 && m_FrameCount >= m_MaxFrames;
			if (recording)
			{
				char name[32];
				std::snprintf(name, sizeof(name), "frame_%05llu.png", static_cast<unsigned long long>(m_FrameCount));
				SaveBackbufferPNG((std::filesystem::path(options.RecordDir) / name).string().c_str(),
					m_Window->GetWidth(), m_Window->GetHeight());
			}
			if (m_Window)
			{
				if (lastFrame && !m_Screenshot.empty())
				{
					SaveBackbufferPNG(m_Screenshot.c_str(), m_Window->GetWidth(), m_Window->GetHeight());
					GB_CORE_INFO("Screenshot saved to {}", m_Screenshot);
				}
				if (!m_Capture.empty())
				{
					SaveBackbufferPNG(m_Capture.c_str(), m_Window->GetWidth(), m_Window->GetHeight());
					GB_CORE_INFO("Frame saved to {}", m_Capture);
					m_Capture.clear();
				}
				const Clock::time_point drawn = Clock::now();
				m_Window->SwapBuffers();
				times.Swap = since(drawn, Clock::now());
				if (m_Window->ShouldClose())
					m_Running = false;
			}
			if (lastFrame)
				m_Running = false;
			const Clock::time_point ended = Clock::now();
			times.Whole = since(begun, ended);
			begun = ended;
			m_LastFrame = times;
		}
		GB_CORE_INFO("Main loop finished after {} frames", m_FrameCount);
	}
}
