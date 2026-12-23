#pragma once
#include "GB/Audio/AudioClip.h"
#include <memory>
#include <string>
#include <vector>

// La isla que se hace sola: the game's own sound effects ("un día de jugo", the director 2026-12-22), synthesized in code (no sound files, no
// licence to track): the strike on wood and on stone, the critical's ring, the pine's creak and its thud on the ground, the rock that breaks,
// the coins of a sale, a purchase, a work built, a piece into the load, the beat's tick and the UI click. CPU only and deterministic (the
// same id gives the same samples), so the tests can measure them. The app plays them through the engine's mixer with a little pitch jitter.
namespace GB::Incremental::Sfx
{
	// The ids Make knows, in a fixed order.
	const std::vector<std::string>& Ids();
	// The clip of `id` (mono, 44.1 kHz, peak <= 0.95); nullptr for an unknown id.
	std::shared_ptr<const GB::AudioClip> Make(const std::string& id);
	// The waves on a beach, to be looped: two of them, each a swell, its break and the water drawn back over the sand.
	std::shared_ptr<const GB::AudioClip> Surf();
}
