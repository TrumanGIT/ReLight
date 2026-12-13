#pragma once  

#include <string>  
#include <vector>  
#include <filesystem>
#include <fstream>
#include <array>
#include "logger.hpp"
#include "nlohmann/json.hpp"
#include "controller.h"

namespace fs = std::filesystem;

constexpr int COL_SIZE = 3;
constexpr int POS_SIZE = 3;

#define FOREACH_BOOL(B) \
B(shadowLight, false) \
B(portalStrict, true) \
B(affectLand, true) \
B(affectWater, true) \
B(neverFades, true) \
B(isPluginLight, false) \
B(randomAnimStart, false) \

#define FOREACH_FLOAT(F) \
F(brightness, 2.0f) \
F(radius, 200.f) \
F(fov, 90.0f) \
F(falloff, 1.f) \
F(nearDistance, 5.f) \
F(depthBias, 1.0f) \
F(ambientRatio, 0.1f) \
F(flickerIntensity, 0.1f) \
F(flickersPerSecond, 0.1f) \
F(flickerAmplitude, 0.0f) \
F(startingFade, 0.f) \
F(size, 2.0f) \
F(cutoffOverride , 0.3f) \

#define BOOL2DEF(B, I) bool B{I};
#define FLOAT2DEF(B, I) float B{I};
#define BOOL2PRINT(C, I) logger::info(" {:30s} : {:s}", #C, C ? "true" : "false");
#define FLOAT2PRINT(C, I) logger::info(" {:30s} : {:.2f}", #C, C);

enum class RELIGHT_FLAGS : uint32_t
{
    kCandle = 1 << 0,
    kChandelier = 1 << 1,
    kFire = 1 << 2,
    kGiantCampfire = 1 << 3,
    kOther = 1 << 4,
    kSpotLight = 1 << 5,
    kIncreasedMergeDistance = 1 << 6,
    kIncreasedMenuXYZScale = 1 << 7,
    kNoMerging = 1 << 8,
    kOutdoor = 1 << 9,
    kPulse = 1 << 10,
    kInverseSquare = 1 << 11,
    kLinear = 1 << 12,
    kBleedFix = 1 << 16
};

// this is vanilla skyrim tesobjectligh flag (cs reused these unused mods) 
enum class TES_LIGHT_FLAGS_EXT
{
    kInverseSquare = 1 << 14,
    kLinear = 1 << 15,
    kBleedFix = 1 << 16
};

inline const std::unordered_map<RELIGHT_FLAGS, std::string> LightFlagNames{
    { RELIGHT_FLAGS::kCandle, "Candle" },
    { RELIGHT_FLAGS::kChandelier, "Chandelier" },
    { RELIGHT_FLAGS::kFire, "Fire" },
    { RELIGHT_FLAGS::kGiantCampfire, "GiantCampfire" },
    { RELIGHT_FLAGS::kOther, "Other" },
    { RELIGHT_FLAGS::kSpotLight, "SpotLight" },
    { RELIGHT_FLAGS::kIncreasedMergeDistance, "IncreasedMergeDistance" },
    { RELIGHT_FLAGS::kIncreasedMenuXYZScale, "IncreasedMenuXYZScale" },
    { RELIGHT_FLAGS::kNoMerging, "NoMerging" },
    { RELIGHT_FLAGS::kOutdoor, "Outdoor" },
    { RELIGHT_FLAGS::kPulse, "Pulse" },
    { RELIGHT_FLAGS::kInverseSquare, "InverseSquare" },
    { RELIGHT_FLAGS::kLinear, "Linear" },
    { RELIGHT_FLAGS::kBleedFix, "BleedFix" }
};

inline constexpr std::array<std::pair<std::uint32_t, std::string_view>, 17> flagNames{ {
    { static_cast<std::uint32_t>(RE::TES_LIGHT_FLAGS::kDynamic),        "Dynamic" },
    { static_cast<std::uint32_t>(RE::TES_LIGHT_FLAGS::kCanCarry),       "CanCarry" },
    { static_cast<std::uint32_t>(RE::TES_LIGHT_FLAGS::kNegative),       "Negative" },
    { static_cast<std::uint32_t>(RE::TES_LIGHT_FLAGS::kFlicker),        "Flicker" },
    { static_cast<std::uint32_t>(RE::TES_LIGHT_FLAGS::kDeepCopy),       "DeepCopy" },
    { static_cast<std::uint32_t>(RE::TES_LIGHT_FLAGS::kOffByDefault),   "OffByDefault" },
    { static_cast<std::uint32_t>(RE::TES_LIGHT_FLAGS::kFlickerSlow),    "FlickerSlow" },
    { static_cast<std::uint32_t>(RE::TES_LIGHT_FLAGS::kPulse),          "Pulse" },
    { static_cast<std::uint32_t>(RE::TES_LIGHT_FLAGS::kPulseSlow),      "PulseSlow" },
    { static_cast<std::uint32_t>(RE::TES_LIGHT_FLAGS::kSpotlight),      "Spotlight" },
    { static_cast<std::uint32_t>(RE::TES_LIGHT_FLAGS::kSpotShadow),     "SpotShadow" },
    { static_cast<std::uint32_t>(RE::TES_LIGHT_FLAGS::kHemiShadow),     "HemiShadow" },
    { static_cast<std::uint32_t>(RE::TES_LIGHT_FLAGS::kOmniShadow),     "OmniShadow" },
    { static_cast<std::uint32_t>(RE::TES_LIGHT_FLAGS::kPortalStrict),   "PortalStrict" },
    { static_cast<std::uint32_t>(TES_LIGHT_FLAGS_EXT::kInverseSquare),  "InverseSquare" },
    { static_cast<std::uint32_t>(TES_LIGHT_FLAGS_EXT::kLinear),         "Linear" },
    { static_cast<std::uint32_t>(TES_LIGHT_FLAGS_EXT::kBleedFix),       "BleedFix" }
} };

struct LightConfig {
    FOREACH_BOOL(BOOL2DEF);
    FOREACH_FLOAT(FLOAT2DEF);
    std::string configPath{};                     // save the path from where this config is loaded
    std::vector<std::string> meshPaths;        // to attach light from config to objects with said mesh path
    std::string menuCategory{};            // catagorise configs in the light editor
    std::string menuName{};                // name as it appears in the editor
    std::string externalEmittance{};      // to make lights change color based on time of day
    RE::TESRegion* emittanceRegion = nullptr;
    std::vector<std::string> refFormIDsAndModNames; // to attach light from config to objects with said reference form id
    std::vector<std::string> baseFormIDsAndModNames; // to attach light from config to objects with said base form id
    std::array<int, COL_SIZE> diffuseColor{255, 162, 61};     // NiPointLightRunflickerTime->data.color for main color
    //std::array<int, COL_SIZE> startingDiffuseColor{};     // NiPointLightRunflickerTime->data.color for main color
    std::array<float, POS_SIZE> position{0, 0, 30};       // RE::NiPointLight->local.translate.x, y z
    std::array<float, POS_SIZE> rotation{ 0, 0, 0 };       // RE::NiPointLight->local.rotation used for spotlights
    FloatKeyframeSequence fadeController{};
    uint32_t flags{ 0 };
    std::vector<int> attachPath; // used to attach the ni light to a certain node of a mesh
    uint32_t configID = 0;       // used to lookup configs fast in flicker calcs ect
    uint16_t jsonIndex = 0;      // used to keep track of multi lights
 
     void printFlags(uint32_t mask, bool isAPluginLight)
    {
        if (!mask) {
            logger::info("  <none>");
            return;
        }

        if (!isAPluginLight) {
            for (const auto& [flag, name] : LightFlagNames) {
                if (mask & static_cast<uint32_t>(flag)) {
                    logger::info("  {}", name);
                }
            }
        }
        else {
            for (const auto& [flag, name] : flagNames) {
                if (mask & static_cast<uint32_t>(flag)) {
                    logger::info("  {}", name);
                }
            }
        }
    }

    void print(bool exterior) {
        if (exterior) logger::info("loading exterior config:");
        logger::info("Path               : {}", configPath);
        for (const auto& mesh : meshPaths) {
            logger::info(" Mesh Path         : {}", mesh);
        }
        for (const auto& refID : refFormIDsAndModNames) {
            logger::info(" RefID and Mod Name : {}", refID);
        }
        logger::info(" Menu name         : {}", menuName);
        FOREACH_BOOL(BOOL2PRINT);
        FOREACH_FLOAT(FLOAT2PRINT);
        logger::info(" position          : [{}, {}, {}] ", position[0], position[1], position[2]);
        logger::info(" color             : [{}, {}, {}] ", diffuseColor[0], diffuseColor[1], diffuseColor[2]);
        logger::info(" config ID: {}", configID);
        logger::info(" json Index: {}", jsonIndex);
        logger::info(" flags    :");

        printFlags(flags, isPluginLight);

        logger::info("externalEmittance='{}' size={}", externalEmittance, externalEmittance.size());

        logger::info(" attachPath    :");
        for (const auto& i : attachPath) {
            logger::info("  {}", i);
        }
    }
    bool operator<(const LightConfig& other) const {
        return configID < other.configID;
    }
};

inline std::string ToUTF8(const fs::path& p) {
    auto u8 = p.u8string();
    return std::string(reinterpret_cast<const char*>(u8.c_str()));
}

inline double truncateDecimals(const float& value, const int& decimals)
{
    double factor = std::pow(10.0f, decimals);
    double newValue = std::floor(value * factor) / factor;
    logger::debug("Truncating value {} to {} decimal places", value, newValue);
    return newValue;
}

inline std::string GetConfigDir() {
    const auto root = std::filesystem::path(REL::Module::get().filename()).parent_path();
    return (root / "Data" / "SKSE" / "Plugins" / PRODUCT_NAME / "Configs" / "").string();
}

inline std::vector<std::string> GetConfigPaths() {
    const fs::path dir = GetConfigDir();

    std::vector<std::string> paths;

    std::error_code ec;
    if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) {
		logger::critical("Config directory {} does not exist.", ToUTF8(dir));
        return paths;
    }

    auto it = fs::recursive_directory_iterator(dir, fs::directory_options::skip_permission_denied, ec);
    fs::recursive_directory_iterator end;

    if (ec) {
        logger::critical("Cannot iterate over {}: {}", ToUTF8(dir), ec.message());
    }

    while (it != end) {
        const auto& p = it->path();

        if (fs::is_regular_file(p, ec) && p.extension() == ".json") {
			logger::info("Found config file: {}", ToUTF8(p));
            paths.push_back(ToUTF8(p));
        }

        ec.clear();

        it.increment(ec);

        if (ec) {
            logger::critical("Skipping path under {}: {}", ToUTF8(dir), ec.message());
            ec.clear();
        }
    }

    return paths;
}

inline bool updateConfigMap (std::vector<LightConfig>& vec, const LightConfig& updatedCfg)
{
    for (auto& existing : vec) {
        if (existing.configID == updatedCfg.configID) {
            existing = updatedCfg;
            return true;
        }
    }
    return false;
}

inline std::string BuildConfigPath(const std::string& fileName)
{
    if (fileName.empty()) {
        return "";
    }

    std::string safeName = fileName;

    std::replace(safeName.begin(), safeName.end(), '~', '_');
    std::replace(safeName.begin(), safeName.end(), ':', '_');
    std::replace(safeName.begin(), safeName.end(), '\\', '_');
    std::replace(safeName.begin(), safeName.end(), '/', '_');

    return "Data/SKSE/Plugins/ReLight/Configs/" + safeName + ".json";
}

//used for in game menu
bool AddMeshPathToAllJsonEntries(const std::string& filePath, const std::string& meshPath); 

bool AddFormIDToAllJsonEntries(
    const std::string& configPath,
    const std::string& formIDStr,
    bool baseID);

std::size_t CountJsonEntriesInFile(const std::string& configPath); 

uint32_t ParseRelightFlags(const nlohmann::json& j);

nlohmann::json RelightFlagsToJson(uint32_t mask);

uint32_t ParseTESLightFlags(const nlohmann::json& j);

nlohmann::json TESLightFlagsToJson(uint32_t mask);

void ApplyTESLightFlags(
    RE::TESObjectLIGH* light,
    const LightConfig& cfg); 

bool loadConfiguration(LightConfig& config, const nlohmann::json& data);

bool saveConfiguration(const LightConfig& config);

bool saveNewConfiguration(LightConfig& config);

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
    bool preserveConfigID);

// used for skyrim lights
void CreateConfigFromPluginLight(LightConfig& cfg, RE::NiLight* niLight, RE::TESObjectLIGH* light, RE::TESObjectREFR* ref, std::string& edid, std::string& modName, bool useBaseID);

void parseTemplates();

std::vector<LightConfig>& findConfigsForMeshPath(std::string& meshPath, bool interior);
