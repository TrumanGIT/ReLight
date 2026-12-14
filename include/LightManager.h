#pragma once

#include "logger.hpp"
#include "LightData.h"


struct LightManager {

    struct PendingMerge {

        RE::ObjectRefHandle refA;
        RE::NiNode* refARoot;
        RE::NiPointer<RE::NiPointLight> light;
        LightConfig winningConfig;
        std::string refALightName; 

    };


  static bool IsAnimationsOn(RE::TESObjectREFR* a_this, RE::FormID baseFormID);

  static void HandleDLC1VCDungeonScriptedFires(RE::TESObjectREFR* a_targetRef);

  static void HandleSkyHavenTempleScriptedFires(RE::TESObjectREFR* a_targetRef);

  static bool HasRelightLight(RE::NiAVObject* a_root);
  
  static std::vector<RE::NiPointLight*> findEnchantmentLights(RE::NiAVObject* root3D);

  static void attachNiPointLightToShadowSceneNode(RE::NiLight* niPointLight, const LightConfig& cfg, RE::TESObjectREFR* a_this);


  static void attachLightUsingAttachPath(const LightConfig& cfg, RE::NiNode* root, RE::NiPointLight* light, RE::FormID refFormID);

  static bool processByFilePath(RE::TESObjectREFR* a_this, std::string meshName, RE::NiNode* a_root, bool isInterior, bool skipExcludes = false);

  static void reinitializeLightsWithinRange(RE::PlayerCharacter* player); 

  static void ReinitializeEnchantmentLights(RE::Actor* player);

  // otherPositions: world positions of the lights merged into p.light (p.light itself not included)
  static void finalizeMerge(PendingMerge& p, const std::vector<RE::NiPoint3>& otherPositions);

  static void AttachDebugMarker(RE::NiNode* a_node, RE::NiLight* light);

  static RE::NiPointLight* cloneNiPointLight(RE::NiPointLight* niPointLight);

  // used for computing closest 7 lights to a tri shape for light flicker prevention
  static void ComputeClosestLights(RE::BSLight* outLights[7], RE::BSLightingShaderProperty* p); 

  //used for updating position 
  static void UpdateLightParent(RE::NiLight* light); 

  static RE::NiLight* AttachLight(
      const LightConfig& cfg,
      RE::NiNode* a_root,
      RE::TESObjectREFR* a_this,
      const std::string& meshName,
      RE::FormID refFormID,
      bool& attachedDebugMarker);
};



