// The textures of VisualCache on the GPU (GB/Visual/SceneVisuals.h, docs/TEXTURAS.md): a material gets the albedo, normal and surface maps of
// its texture; made in the background, a small preview is drawn first and the whole texture takes its place without the pointers changing; a
// new size, no relief and a cleared cache behave. SKIPs (77) without an OpenGL 4.5 context.
#include "GB/Platform/Window.h"
#include "GB/Visual/SceneVisuals.h"
#include "GB/Visual/TextureGraph.h"
#include <glad/gl.h>
#include <vector>
#include <chrono>
#include <cstdio>
#include <string>
#include <thread>

using namespace GB;

namespace
{
	int failures = 0;
	void Check(bool ok, const std::string& what)
	{
		if (!ok) { std::fprintf(stderr, "FAIL: %s\n", what.c_str()); ++failures; }
	}
}

int GBTest_texture_cache(int, char**)
{
	WindowProps props;
	props.Width = 64;
	props.Height = 64;
	props.Visible = false;
	auto window = Window::Create(props);
	if (!window)
	{
		std::fprintf(stderr, "SKIP: no OpenGL 4.5 context\n");
		return 77;
	}
	VisualLibrary library;
	const std::string error = LoadVisuals(R"({ "visuals": {
		"textures": { "dunes": { "albedo": [0.8, 0.7, 0.5], "height": "n", "nodes": { "n": { "op": "noise", "cells": 6, "octaves": 4 } } },
			"fine": { "extends": "dunes", "detail": 2, "scatter": "turn" } },
		"materials": { "sand": { "texture": "dunes" }, "fine": { "texture": "fine" }, "wall": { "texture": "rubble" }, "coat": { "texture": "fur" }, "plain": {} } } })", library);
	Check(error.empty(), "the materials load: " + error);
	if (failures) return 1;

	VisualCache cache(library);
	cache.SetTextureSize(128);
	{
		const Material sand = cache.MaterialFor("sand"), wall = cache.MaterialFor("wall"), coat = cache.MaterialFor("coat"), plain = cache.MaterialFor("plain");
		Check(sand.AlbedoMap && sand.AlbedoMap->GetWidth() == 128 && sand.NormalMap && sand.OcclusionMap && sand.OcclusionMap == sand.MetallicRoughnessMap, "a recipe: every map, made at once at the size asked");
		Check(wall.AlbedoMap && wall.NormalMap && wall.MetallicRoughnessMap, "a pattern with a relief of its own: every map");
		Check(coat.AlbedoMap && !coat.NormalMap && !coat.OcclusionMap, "a pattern that is only a colour: the albedo");
		Check(!plain.AlbedoMap && !plain.NormalMap, "no texture: no maps");
		cache.SetRelief(0.0f);
		Check(cache.MaterialFor("sand").AlbedoMap && !cache.MaterialFor("sand").NormalMap, "no relief: the albedo alone");
		cache.SetRelief(1.0f);
	}

	// a recipe's own size and how it is laid
	{
		const Material fine = cache.MaterialFor("fine");
		Check(fine.AlbedoMap && fine.AlbedoMap->GetWidth() == 256 && fine.Scattered == TextureScatter::Turn && cache.MaterialFor("sand").Scattered == TextureScatter::None, "twice the detail: twice the size, and scattered");
		cache.SetTextureSize(2048);
		Check(cache.TextureSizeOf("fine") == VisualCache::kMaxTexture && cache.TextureSizeOf("dunes") == 2048, "no recipe goes over the largest on its own");
		cache.SetTextureSize(4096);
		Check(cache.TextureSizeOf("fine") == 4096, "unless every texture is asked for larger");
		cache.SetTextureSize(128);
		cache.MaterialFor("sand");
		Check(cache.TextureBytes() == size_t(3) * (128 * 128 * 4 * 4 / 3), "the memory of the three maps, with their smaller levels");
	}

	// the smaller levels of the surface map are the ones that were made for it, not the device's plain mean
	{
		const TextureMaps maps = BakeTexture(library.Textures, "dunes", 128);
		const Material sand = cache.MaterialFor("sand");
		Check(maps.SurfaceMips.size() == 7, "a relief brings its smaller levels");
		for (size_t i = 0; i < maps.SurfaceMips.size() && sand.OcclusionMap; ++i)
		{
			const Image& level = maps.SurfaceMips[i];
			std::vector<uint8_t> got(level.Pixels.size());
			glGetTextureImage(sand.OcclusionMap->GetID(), static_cast<GLint>(i + 1), GL_RGBA, GL_UNSIGNED_BYTE, static_cast<GLsizei>(got.size()), got.data());
			Check(got == level.Pixels, "level " + std::to_string(i + 1) + " of the surface map is on the GPU as it was made");
		}
	}

	cache.ClearTextures();
	cache.SetAsyncTextures(true);
	cache.SetTextureSize(256);
	const Material early = cache.MaterialFor("sand");
	Check(early.AlbedoMap && early.AlbedoMap->GetWidth() == 64 && early.NormalMap && early.NormalMap->GetWidth() == 64 && cache.PendingTextures() == 1, "in the background: a small preview at once");
	int uploaded = 0;
	for (int i = 0; i < 2000 && uploaded == 0; ++i)
	{
		uploaded += cache.UpdateTextures();
		if (uploaded == 0) std::this_thread::sleep_for(std::chrono::milliseconds(5));
	}
	Check(uploaded == 1 && cache.PendingTextures() == 0, "then the whole texture arrives");
	Check(early.AlbedoMap->GetWidth() == 256 && early.NormalMap->GetWidth() == 256 && early.NormalMap->IsValid(), "in the textures the material already pointed at");
	Check(cache.MaterialFor("sand").AlbedoMap == early.AlbedoMap, "and it is not made twice");

	// a texture asked for before the cache was cleared does not land in the new one
	cache.MaterialFor("wall");
	cache.SetTextureSize(128);
	const Material again = cache.MaterialFor("wall");
	Check(again.AlbedoMap && again.AlbedoMap->GetWidth() == 64, "another size: a preview again");
	cache.SetAsyncTextures(false);
	Check(again.AlbedoMap->GetWidth() == 128 && !cache.AsyncTextures(), "leaving the background waits for what is being made");

	if (failures == 0) std::printf("texture_cache: OK\n");
	return failures ? 1 : 0;
}
