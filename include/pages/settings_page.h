#pragma once

#include "../SKSEMenuFramework.h"
#include "../config.h"
#include "../LightData.h"


void __stdcall RenderSettings();

inline void debugLogAllLights() {
	auto* ssNode = RE::BSShaderManager::State::GetSingleton().shadowSceneNode[0];
	if (!ssNode) {
		logger::warn("ShadowSceneNode[0] is null!");
		return;
	}

	auto& rt = ssNode->GetRuntimeData();

	for (auto& light : rt.activeLights) {
		if (!light || !light->light) continue;

		std::string lightName = light->light->name.c_str();

		const auto& lightRt = light->light->GetLightRuntimeData();
		auto it = LightData::configIDToJsonCfg.find(lightRt.unk138);
		if (it == LightData::configIDToJsonCfg.end()) {
			logger::warn("Config ID {:08X} not found in config map", lightRt.unk138);
			continue;
		}

		const auto& cfg = it->second;
		const auto& rot = light->light->local.rotate;

		logger::debug(
			"[Light] '{}'\n"
			"  brightness            {}\n"
			"  startingBrightness    {}\n"
			"  radius                {}\n"
			"  flickerIntensity      {}\n"
			"  flickerRate           {}\n"
			"  flickerMovement       {}\n"
			"  worldPos              {}\n"
			"  unk060                {}\n"
			"  configID              {}\n"
			"  connectedBSPortals    {}\n"
			"  local.rotate row0     {:.3f} {:.3f} {:.3f}\n"
			"  local.rotate row1     {:.3f} {:.3f} {:.3f}\n"
			"  local.rotate row2     {:.3f} {:.3f} {:.3f}",
			lightName,
			lightRt.fade,
			cfg.startingFade,
			lightRt.radius,
			cfg.flickerIntensity,
			cfg.flickersPerSecond,
			cfg.flickerAmplitude,
			light->light->world.translate,
			light->unk060,
			cfg.configID,
			light->portals.size(),
			rot.entry[0][0], rot.entry[0][1], rot.entry[0][2],
			rot.entry[1][0], rot.entry[1][1], rot.entry[1][2],
			rot.entry[2][0], rot.entry[2][1], rot.entry[2][2]
		);

		float r = lightRt.diffuse.red;
		float g = lightRt.diffuse.green;
		float b = lightRt.diffuse.blue;

		logger::debug("  color (raw)       : R={:.3f}, G={:.3f}, B={:.3f}", r, g, b);
		logger::debug("  color (0-255)     : R={:.0f}, G={:.0f}, B={:.0f}", r * 255.0f, g * 255.0f, b * 255.0f);

		if (globals::islInstalled) {

			auto* islRt = Overlay::Get(light->light.get());

			if (!islRt)
				continue;

			logger::debug("Light size {} light cuttoff {}", islRt->size, islRt->cutoffOverride);
			logger::debug("Flags: 0x{:08X}", islRt->flags);
		}
	}

	for (auto& light : rt.activeShadowLights) {
		if (!light || !light->light) continue;

		std::string lightName = light->light->name.c_str();

		if (lightName.size() < 2 || lightName[0] != 'R' || lightName[1] != 'L')
			continue;

		const auto& lightRt = light->light->GetLightRuntimeData();

		auto it = LightData::configIDToJsonCfg.find(lightRt.unk138);
		if (it == LightData::configIDToJsonCfg.end()) {
			logger::warn("Config ID {:08X} not found in config map", lightRt.unk138);
			continue;
		}

		const auto& cfg = it->second;
		const auto& rot = light->light->local.rotate;

		logger::debug(
			"[Shadow Light] '{}'\n"
			"  brightness            {}\n"
			"  startingBrightness    {}\n"
			"  radius                {}\n"
			"  flickerIntensity      {}\n"
			"  flickersPerSecond     {}\n"
			"  worldPos              {}\n"
			"  unk060                {}\n"
			"  configID              {}\n"
			"  local.rotate row0     {:.3f} {:.3f} {:.3f}\n"
			"  local.rotate row1     {:.3f} {:.3f} {:.3f}\n"
			"  local.rotate row2     {:.3f} {:.3f} {:.3f}",
			lightName,
			lightRt.fade,
			cfg.startingFade,
			lightRt.radius,
			cfg.flickerIntensity,
			cfg.flickersPerSecond,
			light->light->world.translate,
			light->unk060,
			cfg.configID,
			rot.entry[0][0], rot.entry[0][1], rot.entry[0][2],
			rot.entry[1][0], rot.entry[1][1], rot.entry[1][2],
			rot.entry[2][0], rot.entry[2][1], rot.entry[2][2]
		);

		if (globals::islInstalled) {

			auto* islRt = Overlay::Get(light->light.get());

			if (!islRt)
				continue;

			logger::debug("Shadow Light size {} light cuttoff {}", islRt->size, islRt->cutoffOverride);
		}
	}
}
