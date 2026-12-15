
#include "config.h"
#include "global.h"
#include "LightManager.h"
#include "utility.h"
#include <algorithm>
#include "forms.h"

using json = nlohmann::json;

#define BOOL2JSON_READ(C, I) \
if (data.contains(#C)) { \
    config.C = data[#C].get<bool>(); \
} \
else { \
    config.C = I; \
} \

#define FLOAT2JSON_READ(C, I) \
if (data.contains(#C)) { \
    config.C = data[#C].get<float>(); \
} \
else { \
    config.C = I; \
} \

	// Resolves a "0x{localFormID}~{modName}" entry to its runtime FormID, using the
	// same rules as parseFormIDs (light plugins keep their FE prefix, everything
	// else drops the load order index). Returns 0 when the entry can't be resolved.
	static RE::FormID ResolveFormIDString(const std::string& id, bool isPluginLight)
	{
		auto tildePos = id.find('~');
		if (tildePos == std::string::npos) {
			logger::warn("Invalid FormID~ModName entry '{}'", id);
			return 0;
		}

		std::string formIDStr = trim(id.substr(0, tildePos));
		std::string modName = trim(id.substr(tildePos + 1));
		toLower(modName);

		try {
			if (formIDStr.starts_with("0x") || formIDStr.starts_with("0X")) {
				formIDStr = formIDStr.substr(2);
			}

			std::uint32_t parsedID = std::stoul(formIDStr, nullptr, 16);
			const bool isLightPlugin = formIDStr.length() <= 3;

			 auto* dataHandler = RE::TESDataHandler::GetSingleton();
			if (!dataHandler) {
				logger::warn("TESDataHandler was null while resolving '{}'", id);
				return 0;
			}

	const	RE::TESFile* file = forms::ResolveTESFileWithFallback(dataHandler, modName, isLightPlugin, isPluginLight);
			if (!file) {
				logger::warn("Invalid mod name '{}' while resolving '{}'", modName, id);
				return 0;
			}

			// light plugins we need to store the full runtime ID so we dont get accidental matches with using just 3 digit forms as the key
			// example light plugin form is parsed as 0x019 and thats all we use there is high chance for unintended match
			if (!isLightPlugin) {
				parsedID &= 0x00FFFFFF;
			}
			else {
				const auto localID = parsedID & 0xFFF;

				parsedID =
					(static_cast<RE::FormID>(file->compileIndex) << 24) |
					(static_cast<RE::FormID>(file->smallFileCompileIndex) << 12) |
					localID;
			}

			return static_cast<RE::FormID>(parsedID);
		}
		catch (const std::exception& e) {
			logger::warn("Failed to resolve '{}': {}", id, e.what());
			return 0;
		}
	}

	// Plugin light configs used to be saved as "<EDID> (<configID>)", where the number was the internal
	// per-session counter. Rebuild the name from the light's real form IDs so old saves show the same
	// name new ones get. Returns an empty string when the name isn't the old generated format (i.e. the
	// user renamed it) or when the IDs can't be resolved, in which case the stored name is kept.
	static std::string RebuildPluginLightMenuName(const LightConfig& config, const json& data)
	{
		const auto open = config.menuName.rfind(" (");
		if (open == std::string::npos || config.menuName.back() != ')') {
			return {};
		}

		const auto hex = config.menuName.substr(open + 2, config.menuName.size() - open - 3);
		const auto isHex = [](char c) {
			return (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
		};
		if (hex.size() != 8 || !std::all_of(hex.begin(), hex.end(), isHex)) {
			return {};
		}

		const std::string edid = config.menuName.substr(0, open);
		if (edid.empty()) {
			return {};
		}

		const auto resolveList = [&](const char* key) {
			std::vector<RE::FormID> ids;
			if (!data.contains(key)) {
				return ids;
			}

			const auto& entries = data[key];
			if (entries.is_string()) {
				auto id = ResolveFormIDString(entries.get<std::string>(), config.isPluginLight);
				if (id != 0) ids.push_back(id);
			}
			else if (entries.is_array()) {
				for (const auto& entry : entries) {
					if (!entry.is_string()) continue;
					auto id = ResolveFormIDString(entry.get<std::string>(), config.isPluginLight);
					if (id != 0) ids.push_back(id);
				}
			}
			return ids;
		};

		const auto baseIDs = resolveList("baseID");
		if (baseIDs.empty()) {
			return {};
		}

		const auto refIDs = resolveList("refID");

		std::string name = std::format("{} [LIGH {:08X}", edid, baseIDs.front());
		for (size_t i = 1; i < baseIDs.size(); ++i) {
			name += std::format(" | LIGH {:08X}", baseIDs[i]);
		}
		for (const auto id : refIDs) {
			name += std::format(" | REF {:08X}", id);
		}
		name += ']';

		return name;
	}

// used for skyrim lights
void CreateConfigFromPluginLight(LightConfig& cfg, RE::NiLight* niLight, RE::TESObjectLIGH* light, RE::TESObjectREFR * ref, std::string& edid, std::string& modName, bool useBaseID) {
	auto& rt = niLight->GetLightRuntimeData();
	cfg.brightness = rt.fade;
	cfg.startingFade = rt.fade;
	cfg.radius = rt.radius.x;

	cfg.diffuseColor[0] = rt.diffuse.red * 255;
	cfg.diffuseColor[1] = rt.diffuse.green * 255;
	cfg.diffuseColor[2] = rt.diffuse.blue * 255;

	cfg.position[0] = niLight->local.translate.x;
	cfg.position[1] = niLight->local.translate.y;
	cfg.position[2] = niLight->local.translate.z;

	RE::NiPoint3 angles;
	niLight->local.rotate.ToEulerAnglesXYZ(angles);

	cfg.rotation[0] = RE::rad_to_deg(angles.x);
	cfg.rotation[1] = RE::rad_to_deg(angles.y);
	cfg.rotation[2] = RE::rad_to_deg(angles.z);
	
	cfg.nearDistance = light->data.nearDistance; 
	cfg.fov = light->data.fov; 
	cfg.falloff = light->data.fallofExponent; 

	cfg.flickerAmplitude = light->data.flickerMovementAmplitude; 
	cfg.flickerIntensity = light->data.flickerIntensityAmplitude;
	cfg.flickersPerSecond = light->data.flickerPeriodRecip; 


	cfg.configID = globals::nextID++;
	cfg.menuCategory = modName;

	// configID is an internal per-session counter (also stored in NiLight::unk138 for lookups),
	// not a form ID, so it must not be shown as if it were one.
	auto displayBaseID = light->GetFormID();
	auto displayRefID = ref ? ref->GetFormID() : 0;
	cfg.menuName = displayRefID
		? std::format("{} [LIGH {:08X} | REF {:08X}]", edid, displayBaseID, displayRefID)
		: std::format("{} [LIGH {:08X}]", edid, displayBaseID);
	cfg.isPluginLight = true;

	cfg.flags = static_cast<uint32_t>(light->data.flags.underlying());

	auto formID = useBaseID ? light->GetFormID() : ref->GetFormID();

	auto formIDandModName = forms::BuildFormIDAndModName(formID, modName);

	// strip load order index (first 2 digits) if not a light plugin
	if ((formID >> 24) != 0xFE) {
		formID &= 0x00FFFFFF;
	}

	// dont know how to set depth bias if no ref is present (handheld lights like torches) 
	if (ref) {
		auto xlig = ref->extraList.GetByType<RE::ExtraLightData>();

		if (xlig) {
			cfg.depthBias = xlig->data.shadowDepthBias;
			logger::debug("extra light data does exist");
		}
		else {
			cfg.depthBias = 5.0f;
		}

		auto extEmittance = LightData::GetPluginLightEmittanceSource(ref);

		if (extEmittance) {
			std::string extEdid = clib_util::editorID::get_editorID(extEmittance);
			cfg.externalEmittance = extEdid;
		}

		if (!useBaseID){
		cfg.refFormIDsAndModNames.push_back(formIDandModName);
		cfg.configPath = BuildConfigPath(formIDandModName);
		
		LightData::AddConfigToMaps(cfg, true, formID);
		}
	}

	if (useBaseID) {
		cfg.baseFormIDsAndModNames.push_back(formIDandModName);
		cfg.configPath = BuildConfigPath(formIDandModName);
	
		LightData::AddConfigToMaps(cfg, false, formID); 
	}


	logger::debug("=== CREATED LIGHT FROM REFLIGHT ===");
	cfg.LightConfig::print(false);

}

bool loadConfiguration(LightConfig& config, const json& data) {
	try {
		if (data.contains("menuName")) {
			config.menuName = data["menuName"].get<std::string>();
		}

		if (data.contains("menuCategory")) {
			config.menuCategory = data["menuCategory"].get<std::string>();
		}

		FOREACH_BOOL(BOOL2JSON_READ)
		FOREACH_FLOAT(FLOAT2JSON_READ)

		if (config.isPluginLight) {
			// old saves named plugin lights with the internal config counter; rebuild from real form IDs
			if (auto rebuiltName = RebuildPluginLightMenuName(config, data); !rebuiltName.empty()) {
				config.menuName = rebuiltName;
			}
		}

			// TODO:: Pulse needs higher like a value of 5
			//halfway through mods lifetime we change flicker dramatically, this is to help existing configs not look terrible. 
			if (config.flickersPerSecond > 1.0f) {
				config.flickersPerSecond = 0.5f;
			}

		config.startingFade = config.brightness;

		if (data.contains("color") && data["color"].is_array()) {
			auto& arr = data["color"];
			for (size_t i = 0; i < std::min(arr.size(), size_t(COL_SIZE)); ++i) {
				auto val = arr[i].get<int>();
				config.diffuseColor[i] = std::clamp(val, 0, 255);
			}
		}

		if (data.contains("position") && data["position"].is_array()) {
			auto& arr = data["position"];
			for (size_t i = 0; i < std::min(arr.size(), size_t(POS_SIZE)); ++i) {
				auto val = arr[i].get<float>(); 
				config.position[i] = val;
			}
		}

		if (data.contains("rotation") && data["rotation"].is_array()) {
			auto& arr = data["rotation"];
			for (size_t i = 0; i < std::min(arr.size(), size_t(POS_SIZE)); ++i) {
				auto val = arr[i].get<float>(); 
				config.rotation[i] = val;
			}
		}

		if (data.contains("flags")) {

			if (config.isPluginLight) config.flags = ParseTESLightFlags(data["flags"]); 
			
			else {
				config.flags = ParseRelightFlags(data["flags"]);
			}
			
		}

		if (data.contains("attachPath") && data["attachPath"].is_array()) {
			config.attachPath.clear();
			for (const auto& v : data["attachPath"]) {
				if (!v.is_number_integer()) continue;
				int idx = v.get<int>();
				if (idx >= 0)
					config.attachPath.push_back(idx);
			}
		}

		if (data.contains("externalEmittance") && data["externalEmittance"].is_string()) {
			std::string editorID = data["externalEmittance"].get<std::string>();
			if (!editorID.empty()) {
				auto* form = RE::TESForm::LookupByEditorID(editorID);
				config.emittanceRegion = form ? form->As<RE::TESRegion>() : nullptr;
				if (!config.emittanceRegion) {
					logger::warn("Failed to find TESRegion for externalEmittance '{}'", editorID);
				}
			}
		}


		if (data.contains("fadeController") && data["fadeController"].contains("keys")) {
			const auto& fc = data["fadeController"];
			const auto s = fc.value("interpolation", std::string("Linear"));
			config.fadeController.interpolation = s == "Step" ? INTERPOLATION::kStep
				: s == "Cubic" ? INTERPOLATION::kCubic
				: INTERPOLATION::kLinear;
			for (const auto& k : fc["keys"]) {
				FloatKeyframe key;
				key.time = k.value("time", 0.0f);
				key.value = k.value("value", 1.0f);
				key.forward = k.value("forward", 0.0f);
				key.backward = k.value("backward", 0.0f);
				config.fadeController.keys.push_back(key);
			}
			std::ranges::sort(config.fadeController.keys, {}, &FloatKeyframe::time);
		}

		return true;
	}
	catch (const json::exception& e) {
		logger::error("cannot read JSON object due to {}", e.what());
		return false;
	}
}

bool saveConfiguration(const LightConfig& config) {
	try {
		std::ifstream inFile(config.configPath);
		if (!inFile.is_open()) {
			logger::error("Failed to open config file for reading: {}", config.configPath);
			return false;
		}

		json data;
		inFile >> data;
		inFile.close();

		// handle multiple json objects in 1 config
		if (!data.is_array()) {
			data = json::array({ data });
		}

		json newEntry;

		json& originalEntry = data[config.jsonIndex];

		if (originalEntry.contains("meshPath")) {
			newEntry["meshPath"] = originalEntry["meshPath"];
		}
		else if (!config.meshPaths.empty()) {
			newEntry["meshPath"] = config.meshPaths;
		}
		else {
			newEntry["meshPath"] = json::array();
		}

		if (originalEntry.contains("refID")) {
			newEntry["refID"] = originalEntry["refID"];
		}
		else if (!config.refFormIDsAndModNames.empty()) {
			if (config.refFormIDsAndModNames.size() == 1) {
				newEntry["refID"] = config.refFormIDsAndModNames.front();
			}
			else {
				newEntry["refID"] = config.refFormIDsAndModNames;
			}
		}

		if (originalEntry.contains("baseID")) {
			newEntry["baseID"] = originalEntry["baseID"];
		}
		else if (!config.baseFormIDsAndModNames.empty()) {
			if (config.baseFormIDsAndModNames.size() == 1) {
				newEntry["baseID"] = config.baseFormIDsAndModNames.front();
			}
			else {
				newEntry["baseID"] = config.baseFormIDsAndModNames;
			}
		}

		newEntry["menuName"] = config.menuName;

		newEntry["externalEmittance"] = config.externalEmittance;

		// Checks if the template already had a group name to re-apply it, otherwise applies an empty menuCategory
		if (!config.menuCategory.empty()) {

			newEntry["menuCategory"] = config.menuCategory;

			logger::info("configuration saved with menu category: {}", newEntry["menuCategory"].get<std::string>());

		} else {

			newEntry["menuCategory"] = "";

			logger::info("configuration saved with an empty menu category.");

		}

#define JSON_WRITE(C, I) newEntry[#C] = config.C;

		FOREACH_BOOL(JSON_WRITE)

			const bool isSpotLight =
			config.isPluginLight
			? (config.flags & static_cast<std::uint32_t>(RE::TES_LIGHT_FLAGS::kSpotlight) ||
				config.flags & static_cast<std::uint32_t>(RE::TES_LIGHT_FLAGS::kSpotShadow))
			: LightData::HasRelightFlag(config.flags, RELIGHT_FLAGS::kSpotLight);

		 float maxRadius = isSpotLight ? 5000.0f : 1000.0f;

		if (config.isPluginLight) maxRadius = config.radius; 

			// brighness useses in game slider copy value for a more stable value
		newEntry["brightness"] = truncateDecimals(config.startingFade, 3);
		// clamp radius as community shaders can send brighntess / radius values to infinity
		newEntry["radius"] = truncateDecimals(std::clamp(config.radius, 0.1f, maxRadius), 2);
		newEntry["fov"] = truncateDecimals(config.fov, 3);
		newEntry["falloff"] = truncateDecimals(config.falloff, 3);
		newEntry["nearDistance"] = truncateDecimals(config.nearDistance, 3);
		newEntry["depthBias"] = truncateDecimals(config.depthBias, 3);
		newEntry["ambientRatio"] = truncateDecimals(config.ambientRatio, 3);
		newEntry["flickerIntensity"] = truncateDecimals(config.flickerIntensity, 3);
		newEntry["flickersPerSecond"] = truncateDecimals(config.flickersPerSecond, 3);
		newEntry["flickerAmplitude"] = truncateDecimals(config.flickerAmplitude, 3);

		//clamp to 0.1f
		newEntry["cutoffOverride"] =
			std::max(0.01f, static_cast<float>(truncateDecimals(config.cutoffOverride, 3)));

		newEntry["size"] =
			std::max(0.01f, static_cast<float>(truncateDecimals(config.size, 3)));

		newEntry["color"] = { config.diffuseColor[0], config.diffuseColor[1], config.diffuseColor[2] };

		newEntry["position"] = { 
			truncateDecimals(config.position[0], 3),
			truncateDecimals(config.position[1], 3),
			truncateDecimals(config.position[2], 3)
		};

		newEntry["rotation"] = {
		truncateDecimals(config.rotation[0], 3),
		truncateDecimals(config.rotation[1], 3),
		truncateDecimals(config.rotation[2], 3)
		};

		if (!config.isPluginLight) newEntry["flags"] = RelightFlagsToJson(config.flags);

		else {
			newEntry["flags"] = TESLightFlagsToJson(config.flags);
		}

		newEntry["attachPath"] = config.attachPath;

		// json index is the pos of json objects in a single json file.
		if (config.jsonIndex >= data.size()) {
			logger::warn("JSON index {} out of bounds, appending to end", config.jsonIndex);
			data.push_back(newEntry);
		}
		else {
			data[config.jsonIndex] = newEntry;
		}

		std::ofstream outFile(config.configPath, std::ios::trunc);
		if (!outFile.is_open()) {
			logger::error("Failed to open config file for writing: {}", config.configPath);
			return false;
		}

		outFile << data.dump(4);

		logger::info("Successfully saved light data to template at {} (index {})", config.configPath, config.jsonIndex);


		return true;
	}
	catch (const std::exception& e) {
		logger::error("Failed to write config {}: {}", config.configPath, e.what());
		return false;
	}


}

bool saveNewConfiguration(LightConfig& config)
{
	try {
		json newEntry;

		newEntry["meshPath"] = config.meshPaths;

		if (!config.refFormIDsAndModNames.empty()) {
			newEntry["refID"] = config.refFormIDsAndModNames;
		}

		if (!config.baseFormIDsAndModNames.empty()) {
			newEntry["baseID"] = config.baseFormIDsAndModNames;
		}

		newEntry["menuCategory"] = config.menuCategory;
		newEntry["menuName"] = config.menuName;
		newEntry["externalEmittance"] = config.externalEmittance;

		logger::info("New configuration saved with an empty menu category by default in the JSON for the user to be free to tweak if he wants to unclutter the menu.");

#define JSON_WRITE(C, I) newEntry[#C] = config.C;
		FOREACH_BOOL(JSON_WRITE)

			bool isSpotLight =
			config.isPluginLight
			? (config.flags & static_cast<std::uint32_t>(RE::TES_LIGHT_FLAGS::kSpotlight) ||
				config.flags & static_cast<std::uint32_t>(RE::TES_LIGHT_FLAGS::kSpotShadow))
			: LightData::HasRelightFlag(config.flags, RELIGHT_FLAGS::kSpotLight);

		 float maxRadius = isSpotLight ? 5000.0f : 1000.0f;

		if (config.isPluginLight) maxRadius = config.radius;

		newEntry["brightness"] = truncateDecimals(config.startingFade, 3);
		newEntry["radius"] = truncateDecimals(std::clamp(config.radius, 0.1f, maxRadius), 3);
		newEntry["fov"] = truncateDecimals(config.fov, 3);
		newEntry["falloff"] = truncateDecimals(config.falloff, 3);
		newEntry["nearDistance"] = truncateDecimals(config.nearDistance, 3);
		newEntry["depthBias"] = truncateDecimals(config.depthBias, 3);
		newEntry["ambientRatio"] = truncateDecimals(config.ambientRatio, 3);
		newEntry["flickerIntensity"] = truncateDecimals(config.flickerIntensity, 3);
		newEntry["flickersPerSecond"] = truncateDecimals(config.flickersPerSecond, 3);
		newEntry["flickerAmplitude"] = truncateDecimals(config.flickerAmplitude, 3);
		newEntry["size"] = truncateDecimals(std::max(0.01f, config.size), 3);
		newEntry["cutoffOverride"] = truncateDecimals(std::max(0.01f, config.cutoffOverride), 3);

		newEntry["color"] = {
			config.diffuseColor[0],
			config.diffuseColor[1],
			config.diffuseColor[2]
		};

		newEntry["position"] = {
			truncateDecimals(config.position[0], 3),
			truncateDecimals(config.position[1], 3),
			truncateDecimals(config.position[2], 3)
		};

		newEntry["rotation"] = {
			truncateDecimals(config.rotation[0], 3),
			truncateDecimals(config.rotation[1], 3),
			truncateDecimals(config.rotation[2], 3)
		};

		if (!config.isPluginLight) newEntry["flags"] = RelightFlagsToJson(config.flags);

		else {
			newEntry["flags"] = TESLightFlagsToJson(config.flags);
		}

		newEntry["attachPath"] = config.attachPath;

		std::filesystem::path outPath(config.configPath);

		if (outPath.empty()) {
			logger::error("saveNewConfiguration: configPath was empty");
			return false;
		}

		std::filesystem::create_directories(outPath.parent_path());

		if (std::filesystem::exists(outPath)) {
			logger::warn("saveNewConfiguration: file already exists at {}", outPath.string());
			return false;
		}

		std::ofstream outFile(outPath, std::ios::trunc);
		if (!outFile.is_open()) {
			logger::error("Failed to open new config file for writing: {}", outPath.string());
			return false;
		}

		outFile << json::array({ newEntry }).dump(4);
		outFile.close();

		logger::info("Successfully created new light config at {}", outPath.string());
		return true;
	}
	catch (const std::exception& e) {
		logger::error("Failed to create new config {}: {}", config.configPath, e.what());
		return false;
	}
}

 bool AddMeshPathToAllJsonEntries(const std::string& filePath, const std::string& meshPath)
{
	try {
		std::ifstream inFile(filePath);
		if (!inFile.is_open()) {
			logger::error("Failed to open config file for reading: {}", filePath);
			return false;
		}

		json data;
		inFile >> data;
		inFile.close();

		if (!data.is_array()) {
			data = json::array({ data });
		}

		bool changed = false;

		for (auto& entry : data) {
			if (!entry.is_object()) {
				continue;
			}

			if (!entry.contains("meshPath")) {
				entry["meshPath"] = meshPath;
				changed = true;
				continue;
			}

			auto& meshField = entry["meshPath"];

			if (meshField.is_string()) {
				std::string existing = meshField.get<std::string>();
				if (existing != meshPath) {
					meshField = json::array({ existing, meshPath });
					changed = true;
				}
			}
			else if (meshField.is_array()) {
				bool found = false;

				for (const auto& item : meshField) {
					if (item.is_string() && item.get<std::string>() == meshPath) {
						found = true;
						break;
					}
				}

				if (!found) {
					meshField.push_back(meshPath);
					changed = true;
				}
			}
			else {
				logger::warn("meshPath in {} was neither string nor array", filePath);
			}
		}

		if (!changed) {
			logger::info("meshPath '{}' already present in all entries of {}", meshPath, filePath);
			return true;
		}

		std::ofstream outFile(filePath, std::ios::trunc);
		if (!outFile.is_open()) {
			logger::error("Failed to open config file for writing: {}", filePath);
			return false;
		}

		outFile << data.dump(4);
		logger::info("Added meshPath '{}' to config file {}", meshPath, filePath);
		return true;
	}
	catch (const std::exception& e) {
		logger::error("Failed updating meshPath in {}: {}", filePath, e.what());
		return false;
	}
 }

 inline bool AddRefIDToFirstJsonObject(
    const std::string& configPath,
    const std::string& refID)
{
    try {
        std::ifstream inFile(configPath);
        if (!inFile.is_open()) {
            logger::error("Failed to open config: {}", configPath);
            return false;
        }

        json data;
        inFile >> data;
        inFile.close();

        if (!data.is_array() || data.empty()) {
            logger::error("Config was not a valid JSON array");
            return false;
        }

        json& firstObj = data[0];

        if (!firstObj.contains("refFormIDsAndModNames")) {
            firstObj["refFormIDsAndModNames"] = json::array();
        }

        auto& refArray = firstObj["refFormIDsAndModNames"];

        for (const auto& existing : refArray) {
            if (existing.is_string() && existing.get<std::string>() == refID) {
                logger::info("Ref ID already exists in config");
                return true;
            }
        }

        refArray.push_back(refID);

        std::ofstream outFile(configPath);
        if (!outFile.is_open()) {
            logger::error("Failed to save config: {}", configPath);
            return false;
        }

        outFile << data.dump(4);

        logger::info("Added ref ID '{}' to {}", refID, configPath);

        return true;
    }
    catch (const std::exception& e) {
        logger::error("AddRefIDToFirstJsonObject failed: {}", e.what());
        return false;
    }
 }

 bool AddFormIDToAllJsonEntries(
	 const std::string& configPath,
	 const std::string& formIDStr,
	 bool baseID)
 {
	 const char* fieldName = baseID ? "baseID" : "refID";

	 try {
		 std::ifstream inFile(configPath);
		 if (!inFile.is_open()) {
			 logger::error("Failed to open config file for reading: {}", configPath);
			 return false;
		 }

		 json data;
		 inFile >> data;
		 inFile.close();

		 if (!data.is_array()) {
			 data = json::array({ data });
		 }

		 bool changed = false;

		 for (auto& entry : data) {
			 if (!entry.is_object()) {
				 continue;
			 }

			 if (!entry.contains(fieldName)) {
				 entry[fieldName] = json::array();
				 entry[fieldName].push_back(formIDStr);
				 changed = true;
				 continue;
			 }

			 auto& idField = entry[fieldName];

			 if (idField.is_string()) {
				 std::string existing = idField.get<std::string>();

				 if (existing != formIDStr) {
					 idField = json::array({ existing, formIDStr });
					 changed = true;
				 }
			 }
			 else if (idField.is_array()) {
				 bool found = false;

				 for (const auto& item : idField) {
					 if (item.is_string() && item.get<std::string>() == formIDStr) {
						 found = true;
						 break;
					 }
				 }

				 if (!found) {
					 idField.push_back(formIDStr);
					 changed = true;
				 }
			 }
			 else {
				 logger::warn("{} in {} was neither string nor array", fieldName, configPath);
			 }
		 }

		 if (!changed) {
			 logger::info("{} '{}' already present in all entries of {}", fieldName, formIDStr, configPath);
			 return true;
		 }

		 std::ofstream outFile(configPath, std::ios::trunc);
		 if (!outFile.is_open()) {
			 logger::error("Failed to open config file for writing: {}", configPath);
			 return false;
		 }

		 outFile << data.dump(4);
		 logger::info("Added {} '{}' to config file {}", fieldName, formIDStr, configPath);

		 return true;
	 }
	 catch (const std::exception& e) {
		 logger::error("Failed updating {} in {}: {}", fieldName, configPath, e.what());
		 return false;
	 }
 }

  inline void parseFormIDs(json& json, const std::string& p, uint16_t jsonIndex, const std::string& key, bool isBaseID)
  {
	  std::vector<std::string> formIDs;
	  if (json.contains(key)) {
		  if (json[key].is_string()) {
			  formIDs.push_back(json[key]);
		  }
		  else if (json[key].is_array()) {
			  formIDs = json[key].get<std::vector<std::string>>();
		  }
	  }

	  if (formIDs.empty()) {
		  return;
	  }

	  LightConfig cfg;
	  loadConfiguration(cfg, json);

	  cfg.configPath = p;
	  cfg.configID = globals::nextID++;
	  cfg.jsonIndex = jsonIndex;

	  if (isBaseID) {
		  cfg.baseFormIDsAndModNames = formIDs;
	  }
	  else {
		  cfg.refFormIDsAndModNames = formIDs;
	  }

	  auto& idsAndModNames = isBaseID ? cfg.baseFormIDsAndModNames : cfg.refFormIDsAndModNames;

	  for (auto& id : idsAndModNames) {
		  toLower(id);
	  }

	  for (const auto& id : idsAndModNames) {
		  if (id.empty()) {
			  continue;
		  }

		  // parsedID is local FormID key
		  RE::FormID runtimeID = ResolveFormIDString(id, cfg.isPluginLight);
		  if (runtimeID == 0) {
		    continue;
		  }

		  if (isBaseID) {
			  if (LightData::HasRelightFlag(cfg.flags, RELIGHT_FLAGS::kOutdoor)) {
				  LightData::baseFormIDToJsonCfgExteriors[runtimeID].push_back(cfg);
				  logger::info("adding base ID outdoor config 0x{:08X}", static_cast<std::uint32_t>(runtimeID));
			  }
			  else {
				  LightData::baseFormIDToJsonCfg[runtimeID].push_back(cfg);
				  logger::info("adding base ID config 0x{:08X}", static_cast<std::uint32_t>(runtimeID));
			  }
		  }
		  else {
			  if (LightData::HasRelightFlag(cfg.flags, RELIGHT_FLAGS::kOutdoor)) {
				  LightData::refFormIDToJsonCfgExteriors[runtimeID].push_back(cfg);
				  logger::info("adding ref ID outdoor config 0x{:08X}", static_cast<std::uint32_t>(runtimeID));
			  }
			  else {
				  LightData::refFormIDToJsonCfg[runtimeID].push_back(cfg);
				  logger::info("adding ref ID config 0x{:08X}", static_cast<std::uint32_t>(runtimeID));
			  }
		  }
		  }

	  // only create one lightconfig object for these maps
	  LightData::configIDToJsonCfg[cfg.configID] = cfg;
	  LightData::defaultConfigs[cfg.configID] = cfg;

	  cfg.print(LightData::HasRelightFlag(cfg.flags, RELIGHT_FLAGS::kOutdoor));
  }

 uint32_t ParseRelightFlags(const nlohmann::json& j)
{
	uint32_t mask = 0;

	auto setFlag = [&](const std::string& f)
		{
			for (const auto& [flag, name] : LightFlagNames) {
				if (f == name) {
					mask |= static_cast<uint32_t>(flag);
					break;
				}
			}
		};

	if (j.is_string()) {
		setFlag(j.get<std::string>());
	}
	else if (j.is_array()) {
		for (const auto& v : j) {
			if (!v.is_string()) continue;
			setFlag(v.get<std::string>());
		}
	}

	return mask;
}

 nlohmann::json RelightFlagsToJson(uint32_t mask) {
	nlohmann::json arr = nlohmann::json::array();

	for (const auto& [flag, name] : LightFlagNames) {
		if (mask & static_cast<uint32_t>(flag)) {
			arr.push_back(name);
		}
	}

	return arr;
}

 uint32_t ParseTESLightFlags(const nlohmann::json& j)
 {
	 uint32_t mask = 0;

	 auto setFlag = [&](const std::string& f)
		 {
			 for (const auto& [flag, name] : flagNames) {
				 if (f == name) {
					 mask |= static_cast<uint32_t>(flag);
					 break;
				 }
			 }
		 };

	 if (j.is_string()) {
		 setFlag(j.get<std::string>());
	 }
	 else if (j.is_array()) {
		 for (const auto& v : j) {
			 if (!v.is_string()) continue;
			 setFlag(v.get<std::string>());
		 }
	 }

	 return mask;
 }

  nlohmann::json TESLightFlagsToJson(uint32_t mask)
 {
	 nlohmann::json arr = nlohmann::json::array();

	 for (const auto& [flag, name] : flagNames) {
		 if (mask & static_cast<uint32_t>(flag)) {
			 arr.push_back(name);
		 }
	 }

	 return arr;
 }


 void ApplyTESLightFlags(
	RE::TESObjectLIGH* light,
	const LightConfig& cfg)
{
	if (!light)
		return;

	light->data.flags =
		static_cast<RE::TES_LIGHT_FLAGS>(cfg.flags);
}

// ini parser already filled the users desired, priority nodes, so these ones have no priority
// doesnet actually sort file path or node name atm.
void sortInPriorityList(const LightConfig& cfg)
{
	for (const auto& meshPath : cfg.meshPaths) {
		if (meshPath.empty()) {
			continue;
		}

		if (std::find(globals::priorityList.begin(),
			globals::priorityList.end(),
			meshPath) == globals::priorityList.end())
		{
			globals::priorityList.push_back(meshPath);
		}
	}
}

//parse json configs 
void parseTemplates() {
	logger::info("Parsing light templates..");
	std::vector<std::string> paths = GetConfigPaths();


	for (const auto& p : paths) {
		logger::info(" reading.. {}", p);

		std::ifstream configFile(p);
		if (!configFile.is_open()) {
			logger::error("Failed to open config file: {}", p);
			continue;
		}

		std::string raw((std::istreambuf_iterator<char>(configFile)), std::istreambuf_iterator<char>());
		json data = json::parse(raw, nullptr, true, true);

		json entries;

		if (data.is_array()) {
			entries = data;
		}
		else if (data.is_object()) {
			entries = json::array({ data });
		}
		else {
			logger::error("Invalid JSON root in {}", p);
			continue;
		}

		uint16_t jsonIndex = 0;

		for (json json : entries) {

			parseFormIDs(json, p, jsonIndex, "refID", false);
			parseFormIDs(json, p, jsonIndex, "baseID", true);

			// create a config for each mesh file path
			std::vector<std::string> meshFilePaths;

			if (json.contains("meshPath")) {
				if (json["meshPath"].is_string()) {
					meshFilePaths.push_back(json["meshPath"].get<std::string>());
				}
				else if (json["meshPath"].is_array()) {
					meshFilePaths = json["meshPath"].get<std::vector<std::string>>();
				}
			}

			if (!meshFilePaths.empty()) {
				LightConfig cfg;
				loadConfiguration(cfg, json);

				cfg.configPath = p;
				cfg.configID = globals::nextID++;
				cfg.jsonIndex = jsonIndex;
				cfg.meshPaths = meshFilePaths;


				for (auto& meshPath : cfg.meshPaths) {
					toLower(meshPath);
				}

				sortInPriorityList(cfg);

				// only create one lightconfig object for these maps
				LightData::configIDToJsonCfg[cfg.configID] = cfg;
				LightData::defaultConfigs[cfg.configID] = cfg;

				// create one lightconfig object for each of these maps
				for (const auto& meshPath : cfg.meshPaths) {
					if (meshPath.empty()) {
						continue;
					}

					if (LightData::HasRelightFlag(cfg.flags, RELIGHT_FLAGS::kOutdoor)) {
						LightData::meshPathToJsonCfgExteriors[meshPath].push_back(cfg);
					}
					else {
						LightData::meshPathToJsonCfg[meshPath].push_back(cfg);
					}
				}

				cfg.print(LightData::HasRelightFlag(cfg.flags, RELIGHT_FLAGS::kOutdoor));
			}

			//used to get the right index to save back too json file for multi light configs
			jsonIndex++;
		}
	}
}

std::vector<LightConfig>& findConfigsForMeshPath(std::string& meshPath, bool interior)
{
	static std::vector<LightConfig> empty;

	if (meshPath.empty()) {
		logger::error("meshPath was empty in find configs for mesh path");
		return empty;
	}

	if (!interior) {
		auto it = LightData::meshPathToJsonCfgExteriors.find(meshPath);
		if (it != LightData::meshPathToJsonCfgExteriors.end()) {
			return it->second;
		}
	}

	auto fallbackIt = LightData::meshPathToJsonCfg.find(meshPath);
	if (fallbackIt != LightData::meshPathToJsonCfg.end()) {
		return fallbackIt->second;
	}

	logger::warn("found meshPath '{}' but no config exists", meshPath);
	return empty;
}

 std::size_t CountJsonEntriesInFile(const std::string& configPath)
{
	try {
		if (configPath.empty()) {
			//logger::warn("CountJsonEntriesInFile: configPath was empty");
			return 0;
		}

		std::ifstream inFile(configPath);
		if (!inFile.is_open()) {
			logger::warn("CountJsonEntriesInFile: failed to open {}", configPath);
			return 0;
		}

		json data;
		inFile >> data;

		if (data.is_array()) {
			return data.size();
		}

		if (data.is_object()) {
			return 1;
		}

		logger::warn("CountJsonEntriesInFile: invalid JSON root in {}", configPath);
		return 0;
	}
	catch (const std::exception& e) {
		logger::error("CountJsonEntriesInFile failed for {}: {}", configPath, e.what());
		return 0;
	}
}

 // for multi lights 
 bool AppendNewConfigEntryFromLight(
	 const std::string& configPath,
	 std::uint16_t jsonIndex,
	 const std::string& menuCategory,
	 const std::string& menuName,
	 RE::NiLight* niLight,
	 const std::string& refIDAndModName,
	 const std::string& baseIDAndModName,
	 const LightConfig& baseCfg,
	 bool refLight,
	 RE::FormID refFormID,
	 RE::FormID baseFormID,
	 bool preserveConfigID)
 {
	 try {
		 if (configPath.empty()) {
			 logger::error("AppendNewConfigEntryFromLight: configPath was empty");
			 return false;
		 }

		 if (!niLight) {
			 logger::error("AppendNewConfigEntryFromLight: niLight was null");
			 return false;
		 }

		 LightConfig cfg;
		 LightData::updateConfigFromLight(cfg, baseCfg, niLight);

		 cfg.position = baseCfg.position;
		 cfg.configPath = configPath;
		 cfg.jsonIndex = jsonIndex;
		 cfg.configID = preserveConfigID ? baseCfg.configID : globals::nextID++;
		 cfg.menuCategory = menuCategory;
		 cfg.menuName = menuName;
		 cfg.refFormIDsAndModNames.clear(); // clear copied baseCfg refs since were adding a new json object to json file
		 if (!refIDAndModName.empty()) {
			 cfg.refFormIDsAndModNames.push_back(refIDAndModName);
		 }

		 cfg.baseFormIDsAndModNames.clear();
		 if (!baseIDAndModName.empty()) {
			 cfg.baseFormIDsAndModNames.push_back(baseIDAndModName);
		 }

		 std::ifstream inFile(configPath);
		 if (!inFile.is_open()) {
			 logger::error("AppendNewConfigEntryFromLight: failed to open {}", configPath);
			 return false;
		 }

		 json data;
		 inFile >> data;
		 inFile.close();

		 if (!data.is_array()) {
			 data = json::array({ data });
		 }

		 json newEntry;

		 if (!cfg.baseFormIDsAndModNames.empty()) {
			 newEntry["baseID"] = cfg.baseFormIDsAndModNames;
		 }

		 if (!cfg.refFormIDsAndModNames.empty()) {
			 cfg.flags |= static_cast<uint32_t>(RELIGHT_FLAGS::kNoMerging);

			 if (cfg.refFormIDsAndModNames.size() == 1) {
				 newEntry["refID"] = cfg.refFormIDsAndModNames.front();
			 }
			 else {
				 newEntry["refID"] = cfg.refFormIDsAndModNames;
			 }
		 }

		 newEntry["menuCategory"] = cfg.menuCategory;
		 newEntry["menuName"] = cfg.menuName;

#define JSON_WRITE(C, I) newEntry[#C] = cfg.C;
		 FOREACH_BOOL(JSON_WRITE)

			 newEntry["brightness"] = truncateDecimals(cfg.startingFade, 2);
		 newEntry["radius"] = truncateDecimals(cfg.radius, 2);
		 newEntry["fov"] = truncateDecimals(cfg.fov, 2);
		 newEntry["falloff"] = truncateDecimals(cfg.falloff, 2);
		 newEntry["nearDistance"] = truncateDecimals(cfg.nearDistance, 2);
		 newEntry["depthBias"] = truncateDecimals(cfg.depthBias, 2);
		 newEntry["ambientRatio"] = truncateDecimals(cfg.ambientRatio, 2);
		 newEntry["flickerIntensity"] = truncateDecimals(cfg.flickerIntensity, 2);
		 newEntry["flickersPerSecond"] = truncateDecimals(cfg.flickersPerSecond, 2);
		 newEntry["flickerAmplitude"] = truncateDecimals(cfg.flickerAmplitude, 2);
		 newEntry["size"] = truncateDecimals(std::max(0.1f, cfg.size), 2);
		 newEntry["cutoffOverride"] = truncateDecimals(cfg.cutoffOverride, 2);

		 newEntry["color"] = {
			 cfg.diffuseColor[0],
			 cfg.diffuseColor[1],
			 cfg.diffuseColor[2]
		 };

		 newEntry["position"] = {
			 truncateDecimals(cfg.position[0], 2),
			 truncateDecimals(cfg.position[1], 2),
			 truncateDecimals(cfg.position[2], 2)
		 };

		 newEntry["rotation"] = {
			 truncateDecimals(cfg.rotation[0], 2),
			 truncateDecimals(cfg.rotation[1], 2),
			 truncateDecimals(cfg.rotation[2], 2)
		 };

		 newEntry["flags"] = RelightFlagsToJson(cfg.flags);
		 newEntry["attachPath"] = cfg.attachPath;

		 if (jsonIndex > data.size()) {
			 logger::warn(
				 "AppendNewConfigEntryFromLight: jsonIndex {} > data.size() {}, appending instead",
				 jsonIndex,
				 data.size());

			 data.push_back(newEntry);
			 cfg.jsonIndex = static_cast<std::uint16_t>(data.size() - 1);
		 }
		 else {
			 data.insert(data.begin() + static_cast<std::ptrdiff_t>(jsonIndex), newEntry);
		 }

		 std::ofstream outFile(configPath, std::ios::trunc);
		 if (!outFile.is_open()) {
			 logger::error("AppendNewConfigEntryFromLight: failed to write {}", configPath);
			 return false;
		 }

		 outFile << data.dump(4);

		 LightData::configIDToJsonCfg[cfg.configID] = cfg;
		 LightData::defaultConfigs[cfg.configID] = cfg;

		 if (refLight) {
			 if (LightData::HasRelightFlag(cfg.flags, RELIGHT_FLAGS::kOutdoor)) {
				 LightData::refFormIDToJsonCfgExteriors[refFormID].push_back(cfg);
			 }
			 else {
				 LightData::refFormIDToJsonCfg[refFormID].push_back(cfg);
			 }

			 logger::info(
				 "AppendNewConfigEntryFromLight: added ref config '{}' at {} index {}",
				 cfg.menuName,
				 cfg.configPath,
				 cfg.jsonIndex);
		 }
		 else {
			 if (LightData::HasRelightFlag(cfg.flags, RELIGHT_FLAGS::kOutdoor)) {
				 LightData::baseFormIDToJsonCfgExteriors[baseFormID].push_back(cfg);
			 }
			 else {
				 LightData::baseFormIDToJsonCfg[baseFormID].push_back(cfg);
			 }

			 logger::info(
				 "AppendNewConfigEntryFromLight: added base config '{}' at {} index {}",
				 cfg.menuName,
				 cfg.configPath,
				 cfg.jsonIndex);
		 }

		 return true;
	 }
	 catch (const std::exception& e) {
		 logger::error("AppendNewConfigEntryFromLight failed: {}", e.what());
		 return false;
	 }
 }