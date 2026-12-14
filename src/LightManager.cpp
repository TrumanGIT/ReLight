#include "LightManager.h"
#include "Utility.h"
#include "config.h"
#include "LightAttachmentHooks.h"
#include "forms.h"
#include "LightMerger.h"

#include <ClibUtil/EditorID.hpp>
#include <chrono>
#include <type_traits>
#include <array>

bool LightManager::IsAnimationsOn(RE::TESObjectREFR* a_this, RE::FormID baseFormID)
{
	// handle scripted fires
	// 1. Sky Haven chain activated
	// 2. Castle Volkihar
	if (baseFormID == 0x000AA71C || baseFormID == 0x0201838F) {

		float val = 0.0f;
		a_this->GetGraphVariableFloat("fToggleBlend", val);

		if (val == 0.0f) {
			logger::info("scripted Fire Skipped");
			return false;
		}

		return true;
	}

	return true; 
}

void LightManager::HandleDLC1VCDungeonScriptedFires(RE::TESObjectREFR* a_targetRef) {
	{
		if (!a_targetRef)
			return;

		constexpr RE::FormID targetBaseID = 0x0201838F;

		auto* base = a_targetRef->GetBaseObject();
		if (!base || base->GetFormID() != targetBaseID)
			return ;

		auto* player = RE::PlayerCharacter::GetSingleton();
		if (!player)
			return;

		auto* cell = player->GetParentCell();
		if (!cell)
			return;

		bool isInterior = cell->IsInteriorCell();

		auto* niObj = a_targetRef->Get3D();
		if (!niObj)
			return;

		auto* root = netimmerse_cast<RE::NiNode*>(niObj);
		if (!root)
			return;

		if (LightManager::HasRelightLight(root))
			return;

		auto* model = base->As<RE::TESModel>();
		if (!model)
			return;

		std::string meshName = extractMeshName(model->GetModel());
		toLower(meshName);

		bool attached =
			LightManager::processByFilePath(
				a_targetRef,
				meshName,
				root,
				isInterior, true);

		if (attached) {
			logger::info(
				"Activated contents light attached to {:08X}",
				a_targetRef->GetFormID());

			globals::baseFormsWithAttachedLights.emplace(
				base->GetFormID());

			if (globals::removeFakeGlowOrbs) {
				if (auto* node = niObj->AsNode()) {
					glowOrbRemover(node);
				}
			}
		}

		RE::TES::GetSingleton()->ForEachReferenceInRange(
			player,
			500.0f,
			[&](RE::TESObjectREFR* ref)
			{
				if (!ref)
					return RE::BSContainer::ForEachResult::kContinue;

				auto* base = ref->GetBaseObject();
				if (!base || base->GetFormID() != targetBaseID)
					return RE::BSContainer::ForEachResult::kContinue;

				auto* niObj = ref->Get3D();
				if (!niObj)
					return RE::BSContainer::ForEachResult::kContinue;

				auto* root = netimmerse_cast<RE::NiNode*>(niObj);
				if (!root)
					return RE::BSContainer::ForEachResult::kContinue;

				if (LightManager::HasRelightLight(root))
					return RE::BSContainer::ForEachResult::kContinue;

				auto* model = base->As<RE::TESModel>();
				if (!model)
					return RE::BSContainer::ForEachResult::kContinue;

				std::string meshName = extractMeshName(model->GetModel());
				toLower(meshName);

				bool attached =
					LightManager::processByFilePath(
						ref,
						meshName,
						root,
						isInterior, true);

				if (attached) {
					logger::info(
						"Activated contents light attached to {:08X}",
						ref->GetFormID());

					globals::baseFormsWithAttachedLights.emplace(
						base->GetFormID());

					if (globals::removeFakeGlowOrbs) {
						if (auto* node = niObj->AsNode()) {
							glowOrbRemover(node);
						}
					}
				}

				return RE::BSContainer::ForEachResult::kContinue;
			});
	}

	//light flicker prevention will block otherwise
	LightData::ResetTriLightCache(); 
}

void LightManager::HandleSkyHavenTempleScriptedFires(RE::TESObjectREFR* a_targetRef)
{
	constexpr RE::FormID skyHavenLeverRefID = 0x000511A4;
	constexpr RE::FormID skyHavenFlameBaseID = 0x000AA71C;

	if (a_targetRef->GetFormID() != skyHavenLeverRefID)
		return;

	auto* player = RE::PlayerCharacter::GetSingleton();
	if (!player) return;

	auto* cell = player->GetParentCell();
	if (!cell) return;

	bool isInterior = cell->IsInteriorCell();

	RE::TES::GetSingleton()->ForEachReferenceInRange(player, 10000.0f, [&](RE::TESObjectREFR* ref) {
		if (!ref) return RE::BSContainer::ForEachResult::kContinue;

		auto* base = ref->GetBaseObject();
		if (!base || base->GetFormID() != skyHavenFlameBaseID)
			return RE::BSContainer::ForEachResult::kContinue;

		auto* niObj = ref->Get3D();
		if (!niObj) return RE::BSContainer::ForEachResult::kContinue;

		auto* root = netimmerse_cast<RE::NiNode*>(niObj);
		if (!root) return RE::BSContainer::ForEachResult::kContinue;

		auto* bm = base->As<RE::TESModel>();
		if (!bm) return RE::BSContainer::ForEachResult::kContinue;

		auto meshName = extractMeshName(std::string(bm->GetModel()));
		toLower(meshName);

		bool attached = LightManager::processByFilePath(ref, meshName, root, isInterior);
		if (attached) {
			logger::info("Sky Haven flame activated, attaching light to ref: {:08X}", ref->GetFormID());
			globals::baseFormsWithAttachedLights.emplace(base->GetFormID());
			if (globals::removeFakeGlowOrbs) {
				auto* node = niObj->AsNode();
				if (node) glowOrbRemover(node);
			}
		}

		return RE::BSContainer::ForEachResult::kContinue;
	});


	//light flicker prevention will block otherwise
	LightData::ResetTriLightCache();
}

bool LightManager::HasRelightLight(RE::NiAVObject* a_root)
{
	if (!a_root)
		return false;

	auto node = a_root->AsNode();
	if (!node)
		return false;

	const auto& children = node->GetChildren();
	for (auto& child : children)
	{
		if (!child)
			continue;

		const char* rawName = child->name.c_str();
		if (!rawName)
			continue;

		std::string_view name(rawName);

		// RL prefix filter (your rule)
		if (name.size() < 2 || name[0] != 'R' || name[1] != 'L')
			continue;

		if (netimmerse_cast<RE::NiPointLight*>(child.get()))
			return true;
	}

	return false;
}

// Look for an existing enchantment light.
std::vector<RE::NiPointLight*> LightManager::findEnchantmentLights(RE::NiAVObject* node)
{
	std::vector<RE::NiPointLight*> lights;

	if (!node) {
		return lights;
	}

	if (auto* light = netimmerse_cast<RE::NiPointLight*>(node)) {
		const char* name = light->name.c_str();

		if (name &&
			name[0] == 'R' &&
			name[1] == 'L' &&
			light->fadeAmount == 5.0f) {
			lights.push_back(light);
		}
	}

	if (auto* niNode = node->AsNode()) {
		for (auto& child : niNode->children) {
			auto childLights = findEnchantmentLights(child.get());
			lights.insert(lights.end(), childLights.begin(), childLights.end());
		}
	}

	return lights;
}

//ATTACH LIGHTS AT CORRECT MESH INDEX, USEFULL FOR TORCHES WHERE LIGHT MUST BE INSERTED TO SPECIFIC SPOT
void LightManager::attachLightUsingAttachPath(
	const LightConfig& cfg,
	RE::NiNode* root,
	RE::NiPointLight* light,
	RE::FormID refFormID)
{
	if (!root || !light) {
		logger::warn("attachLightUsingAttachPath: null root or light");
		return;
	}

	RE::NiAVObject* current = root;

	for (int index : cfg.attachPath) {
		auto* node = current->AsNode();
		if (!node) {
			logger::warn("attachLightUsingAttachPath: object is not a NiNode");
			return;
		}

		auto& children = node->GetChildren();

		using ChildArray = std::remove_reference_t<decltype(children)>;
		using ChildIndex = ChildArray::size_type;

		if (index < 0) {
			logger::warn("attachLightUsingAttachPath: index {} out of bounds", index);
			return;
		}

		auto childIndex = static_cast<ChildIndex>(index);

		if (childIndex >= children.size() || !children[childIndex]) {
			logger::warn("attachLightUsingAttachPath: index {} out of bounds", index);
			return;
		}

		current = children[childIndex].get();
	}

	auto* finalNode = current->AsNode();
	if (!finalNode) {
		logger::warn("attachLightUsingAttachPath: final target is not a NiNode");
		return;
	}

	auto finalNodeName = finalNode->name.c_str();

	finalNode->AttachChild(light);

	logger::debug("attached light to node {} on ref {:08X}", finalNodeName, refFormID);
}

// ATTACH NI POINT LIGHT TO SHADOW SCENE NODE TO GET BS LIGHT IN RETURN. BS LIGHT IS THE LIGHT YOU VISUALLY SEE RENDERED IN GAME
//BS LIGHT READS ITS NI POINT LIGHT DATA EVERY FRAME
void LightManager::attachNiPointLightToShadowSceneNode(RE::NiLight* niPointLight, const LightConfig& cfg, RE::TESObjectREFR* a_this) {

	//logger::info("attempting to create NiPointLight BSlight and attach to ShadowSceneNode");

	if (!niPointLight) {
		logger::error("createShadowSceneNode: niPointLight is null");
		return;
	}

	RE::ShadowSceneNode::LIGHT_CREATE_PARAMS params = LightData::makeLightParams(cfg);

	logger::debug("Light paramaters for ref {:08X} created for light {}",a_this->GetFormID(), niPointLight->name.c_str() );

	LightData::printLightParams(params);

	auto* shadowSceneNode = RE::BSShaderManager::State::GetSingleton().shadowSceneNode[0];

	if (!shadowSceneNode) {
		logger::warn("no shadow scene node to grab in (createShadowSceneNode()");
		return;
	}

	RE::BSLight* bsLight = shadowSceneNode->AddLight(niPointLight, params);

	if (!bsLight) {
		logger::warn("no BSLight {} created for ref {:08X}", niPointLight->name.c_str(), a_this->GetFormID());
		return;
	}
	
	uint32_t flags = cfg.flags; 

	// we set this unussed fade amount so we can fast lookup what lights belong to what kind of sources during is light affecting surface hook 
	if (LightData::HasRelightFlag(flags, RELIGHT_FLAGS::kCandle)) {
		bsLight->light->fadeAmount = 1;
	}

	else if (LightData::HasRelightFlag(flags, RELIGHT_FLAGS::kChandelier)) {
		bsLight->light->fadeAmount = 2;
	}

	else if (LightData::HasRelightFlag(flags, RELIGHT_FLAGS::kFire)) {
		bsLight->light->fadeAmount = 3;
	}

}


bool LightManager::processByFilePath(RE::TESObjectREFR* a_this,  std::string meshName, RE::NiNode* a_root, bool isInterior, bool skipExcludes) {

	// get prioirty match from priority list since we use parital matching this prevents unintended matches
	 std::string meshNameMatch = findPriorityMatch(meshName);

	 const auto refFormID = a_this->GetFormID();

	 if (meshNameMatch.empty()) {
		 //logger::info("found no match for {} ", meshName);
		 return false;
	 } 

	 logger::debug(" meshNameMatch = {}", meshNameMatch); 

	 if (!skipExcludes && forms::isExclude(meshName, a_this)) return true;

	const auto& cfgs = findConfigsForMeshPath(meshNameMatch, isInterior);

	if (cfgs.empty()) {
		logger::warn("cfgs is empty for ref {:08X}, with name {} ", refFormID, meshName);
		return false;
	}

	logger::debug("file path match found {}, Processing ref {:08X} ", meshName, refFormID);

	uint32_t flags = cfgs[0].flags;

	const auto allowLightMerge = cfgs[0].shadowLight ? globals::enableShadowLightMerging : globals::enableLightMerging;

	const auto isMultiLight = cfgs.size() > 1; 

	// not a multi light, send off to merging logic
	if (!isMultiLight && allowLightMerge && !LightData::HasRelightFlag(flags, RELIGHT_FLAGS::kNoMerging)) {
		auto cloneLight = cloneNiPointLight(LightData::masterNiPointLight.light.get());
		if (!cloneLight) {
			logger::warn("Failed to clone NiPointLight for ref {:08X} with mesh '{}' )", refFormID, meshName);
			return false;
		}

		LightMerger::Defer(a_this, cloneLight, cfgs[0], a_root);
	}

	// multi lights cant cleanly merge so just attach right now
	else {
		 bool alreadyAttachedDebugMarker = false;

		for (auto& cfg : cfgs) {
			auto* light = LightManager::AttachLight(
				cfg,
				a_root,
				a_this,
				meshNameMatch,
				refFormID,
				alreadyAttachedDebugMarker);

			if (!light) {
				logger::warn("AttachLight failed for ref {:08X} with mesh '{}'", refFormID, meshNameMatch);
				continue; 
			}
		}

		// light flicker prevention blocks newly spawned torch and candle lights from activators.
		// this should help
		LightData::InvalidateTriLightCacheForActivator(a_this); 
	
	}
	return true;
}

void LightManager::reinitializeLightsWithinRange(RE::PlayerCharacter* player) {

	logger::debug("reinitializing lights within range");

	
	{
		std::scoped_lock lock(globals::refsWithAttachedLightsMutex);
		globals::refsWithAttachedLights.clear();
	}

	
	
	RE::TES::GetSingleton()->ForEachReferenceInRange(player, 15000, [](RE::TESObjectREFR* ref) {

		if (!ref) return RE::BSContainer::ForEachResult::kContinue;

		const auto baseObject = ref->GetBaseObject();

		auto baseFormID = baseObject ? baseObject->GetFormID() : 0;

		if (baseFormID == 0) return RE::BSContainer::ForEachResult::kContinue;

		for (const auto& formID : globals::baseFormsWithAttachedLights) {

			if (baseFormID == formID) {
				//logger::debug("baseForm ref that needs reinitializing found")

						auto root = ref->Get3D(); 

						if (!root) return RE::BSContainer::ForEachResult::kContinue;

						auto bsFadeNode = root->AsNode();

						if (!bsFadeNode) return RE::BSContainer::ForEachResult::kContinue;

						//surf children for light
						for (auto& child : bsFadeNode->GetChildren()) {
							if (!child) continue;

							// exclude non relight lights
							auto name = std::string_view(child->name.c_str());
							if (name.size() < 2 || name[0] != 'R' || name[1] != 'L')
								continue;

							RE::NiPointLight* light = netimmerse_cast<RE::NiPointLight*>(child.get());

							if (!light) continue;

							auto it = LightData::configIDToJsonCfg.find(light->GetLightRuntimeData().unk138);

							if (it == LightData::configIDToJsonCfg.end()) {
								logger::warn("attempted to reinitialize light {} but its config ID {} wasent found for ref {:08X}", name, light->GetLightRuntimeData().unk138, ref->GetFormID());
								continue;
							}

							const auto& config = it->second;

								auto* ssNode = RE::BSShaderManager::State::GetSingleton().shadowSceneNode[0];
								if (!ssNode) {
									logger::warn("ShadowSceneNode[0] is null!");
									continue;
								}
								bool bsLightExists = false;

								for (RE::NiPointer<RE::BSShadowLight> bsLight : ssNode->activeShadowLights) {

									if (!bsLight)
										continue;

									if (bsLight->light.get() == light) {
										logger::debug("shadow light {} with ID {} exists already for ref {:08X} skipping reinitialization", light->name, static_cast<void*>(light), ref->GetFormID());
										bsLightExists = true;
										break;
									}
								}

								if (!bsLightExists) {
									logger::debug("reintializing light {} for ref {:08X} is shadow = {}", light->name, ref->GetFormID(), config.shadowLight);

									//reset light data incase user had changed them since then
									//LightData::setNiPointLightDataFromCfg(light, config);
									auto p = LightData::makeLightParams(config);
									auto reattachedBSLight = ssNode->AddLight(light, p);

									if (!reattachedBSLight) return RE::BSContainer::ForEachResult::kContinue;

									uint32_t flags = config.flags;

									if (LightData::HasRelightFlag(flags, RELIGHT_FLAGS::kCandle)) {
										reattachedBSLight->unk060 = 1;
										continue;
									}

									if (LightData::HasRelightFlag(flags, RELIGHT_FLAGS::kChandelier)) {
										reattachedBSLight->unk060 = 2;
										continue; 
									}

									if (LightData::HasRelightFlag(flags, RELIGHT_FLAGS::kFire)) {
										reattachedBSLight->unk060 = 3;
									}
								}

						}
			}
		}
	});
	
		std::scoped_lock refsLock(globals::refsWithAttachedLightsMutex);
		{ globals::refsWithAttachedLights.clear(); }
	
}

void LightManager::ReinitializeEnchantmentLights(RE::Actor* player)
{
	if (!player) {
		return;
	}

	auto* player3D = player->Get3D(false);
	if (!player3D) {
		return;
	}

	auto lights = LightManager::findEnchantmentLights(player3D);

	if (lights.empty()) {
		return;
	}

	auto* ssNode = RE::BSShaderManager::State::GetSingleton().shadowSceneNode[0];
	if (!ssNode) {
		logger::warn("ShadowSceneNode[0] is null!");
		return;
	}

	for (auto* light : lights) {
		if (!light) {
			continue;
		}

		bool lightExists = false;

		for (RE::NiPointer<RE::BSLight> bsLight : ssNode->activeLights) {
			if (bsLight && bsLight->light.get() == light) {
				lightExists = true;
				break;
			}
		}

		if (!lightExists) {
			for (RE::NiPointer<RE::BSShadowLight> bsLight : ssNode->activeShadowLights) {
				if (bsLight && bsLight->light.get() == light) {
					lightExists = true;
					break;
				}
			}
		}

		if (lightExists) {
			continue;
		}

		auto it = LightData::configIDToJsonCfg.find(
			light->GetLightRuntimeData().unk138);

		if (it == LightData::configIDToJsonCfg.end()) {
			logger::warn(
				"attempted to reinitialize light {} but its config ID {} wasn't found.",
				light->name,
				light->GetLightRuntimeData().unk138);
			continue;
		}

		const auto& config = it->second;

		logger::debug(
			"Reinitializing enchantment light {} for player {:08X}",
			light->name,
			player->GetFormID());

		auto p = LightData::makeLightParams(config);
		auto reattachedBSLight = ssNode->AddLight(light, p);

		if (!reattachedBSLight) {
			logger::warn(
				"Failed to reinitialize enchantment light {} for player",
				light->name);
		}
	}
}

void LightManager::finalizeMerge(PendingMerge& p, const std::vector<RE::NiPoint3>& otherPositions) {

	const auto light = p.light.get(); 

	 if (!light) return; 

	const auto refA = p.refA.get();
	 if (!refA) return;

	 LightData::setNiPointLightDataFromCfg(p.light.get(), p.winningConfig, refA->GetScale());

	 p.light->name = "RL" + p.refALightName;

	 if (globals::enableDebugLightBulbs) {
		 AttachDebugMarker(p.refARoot, light);
	 }

	 // no merges so just attach as is
	 if (otherPositions.empty()) {
		 LightManager::attachNiPointLightToShadowSceneNode(p.light.get(), p.winningConfig, refA.get());
		 return;
	 }

		 // light world positions: this light first, then every light merged into it.
		 // these are the actual flame / attach points, not the refs origins
		 std::vector<RE::NiPoint3> positions;
		 positions.reserve(otherPositions.size() + 1);

		 positions.push_back(p.light->world.translate);
		 positions.insert(positions.end(), otherPositions.begin(), otherPositions.end());

		 const int mergeCount = static_cast<int>(positions.size());  // includes this light


		// bool isFire = p.winningConfig.flags & static_cast<uint32_t>(LIGHT_FLAGS::kFire); 


		 RE::NiPoint3 worldMid{};
		 float sumX = 0, sumY = 0;
		 for (const auto& pos : positions) { sumX += pos.x; sumY += pos.y; }
		 worldMid.x = sumX / positions.size();
		 worldMid.y = sumY / positions.size();
		 worldMid.z = positions[0].z;
		 // how far the outermost merged light is from the new merged position
		 float spread = 0.0f;
		 for (const auto& pos : positions) {
			 spread = std::max(spread, worldMid.GetDistance(pos));
		 }

		 // near duplicate meshes stacked on each other (fxfirewithembers + its lgo variant) get no boost,
		 // otherwise those cases are hard for users to configure
		 if (spread > 25.0f) {

			 // fade: diminishing bonus. the first merge adds the most, every next merge adds
			 // lightMergeDecay times the previous bonus. approaches lightFadeMax, never passes it.
			 const float r = std::clamp(globals::lightMergeDecay, 0.0f, 0.99f);
			 const float fadeMultiplier =
				 1.0f + (globals::lightFadeMax - 1.0f) * (1.0f - std::pow(r, static_cast<float>(mergeCount - 1)));

			 p.light->fade *= fadeMultiplier;

			 // radius: the light moved to the median, so add back the distance to the outermost member
			 // so it still reaches as far past it as before. capped by lightRadiusMax.
			 // only x and y are the radius, z holds the spot light fov and must not be scaled
			 const float baseRadius = p.light->radius.x;
			 const float newRadius = std::min(baseRadius + spread, baseRadius * globals::lightRadiusMax);

			 p.light->radius.x = newRadius;
			 p.light->radius.y = newRadius;

			 logger::debug("[LightMerge] {} lights, spread {:.1f}, fade x{:.2f}, radius {:.1f} -> {:.1f}",
				  mergeCount, spread, fadeMultiplier, baseRadius, newRadius);
		 }


		 // iterate toward  median
		 for (int iter = 0; iter < 20; iter++) {
			 float numX = 0, numY = 0, denom = 0;
			 for (const auto& pos : positions) {
				 float dx = worldMid.x - pos.x;
				 float dy = worldMid.y - pos.y;
				 float dist = std::sqrt(dx * dx + dy * dy);
				 if (dist < 0.001f) continue; // skip if basically at this point
				 float w = 1.0f / dist;
				 numX += pos.x * w;
				 numY += pos.y * w;
				 denom += w;
			 }
			 if (denom < 0.001f) break;
			 worldMid.x = numX / denom;
			 worldMid.y = numY / denom;
		 }

		 auto* parent = p.light->parent; 

		 if (!parent) {
			 logger::warn("light parent was null cant finish merging light"); 
			 return; 
		 }

		 // worldMid.z is already this light's own world height, so no local z offset gets added back
		 RE::NiTransform invTransform = parent->world.Invert();
		 RE::NiPoint3 localMid = invTransform * worldMid;

		 logger::debug(
			 "[LightMerge:BEFORE] '{}' on ref {:08X} merging {} lights\n"
			 "  local.translate {}",
			 p.light->name.c_str(), refA->GetFormID(), mergeCount,
			 p.light->local.translate
		 );

		 p.light->local.translate = localMid;

		 // used to store merged lights position, needed for flicker calcs, all 3 fields unused by ni lights so its perfect
		 p.light->worldBound.center = localMid; 

			 RE::NiUpdateData updateData{};
			 updateData.time = 0.0f;
			 updateData.flags = RE::NiUpdateData::Flag::kDirty;
			 parent->UpdateTransformAndBounds(updateData);


		logger::debug(
			 "[LightMerge:AFTER] '{}' on ref {:08X} merged {} lights\n"
			 "  radius {}\n"
			 "  fade {}\n"
			 "  local.translate {}",
			 p.light->name.c_str(), refA->GetFormID(), mergeCount,
			 p.light->radius,
			 p.light->fade,
			 p.light->local.translate
		);

	 LightManager::attachNiPointLightToShadowSceneNode(p.light.get(), p.winningConfig, refA.get());

	 // light flicker prevention blocks newly spawned torch and candle lights from activators.
	 // this should help

	 LightData::InvalidateTriLightCacheForActivator(refA.get());
}

void LightManager::AttachDebugMarker(RE::NiNode* a_node, RE::NiLight* light)
{
	if (!a_node || !light) {
		logger::debug("AttachDebugMarker: null a_node or light");
		return;
	}
	//if (!a_node->parent) {
	//logger::debug("AttachDebugMarker: a_node has no parent, skipping debug marker attach");
		//return;
	//}

	RE::NiPointer<RE::NiNode> loadedModel;
	constexpr RE::BSModelDB::DBTraits::ArgsType args{};
	if (const auto error = Demand("marker_light.nif", loadedModel, args); error == RE::BSResource::ErrorCode::kNone) {
		if (const auto clonedModel = loadedModel->Clone()) {
			loadedModel.reset();
			auto clonedModelAsNode = clonedModel->AsNode();
			if (!clonedModelAsNode) {
				logger::debug("AttachDebugMarker: could not cast cloned model as node, skipping");
				return;
			}
			a_node->AttachChild(clonedModelAsNode);
			clonedModelAsNode->local.translate = light->local.translate;
			logger::debug("AttachDebugMarker: attached marker at translate ({}, {}, {})",
				light->local.translate.x, light->local.translate.y, light->local.translate.z);
		}
		else {
			logger::debug("AttachDebugMarker: clone failed for debug light marker");
		}
	}
	else {
		logger::debug("AttachDebugMarker: failed to load marker_light.nif");
	}
}

RE::NiPointLight* LightManager::cloneNiPointLight(RE::NiPointLight* niPointLight) {

	if (!niPointLight) {
		logger::warn("no ni point light to clone!");
		return nullptr;
	}

	auto cloneAsNiAv = niPointLight->Clone();
	if (!cloneAsNiAv) {
		logger::error("Failed to clone NiNode");
		return nullptr;
	}

	auto niPointLightClone = netimmerse_cast<RE::NiPointLight*>(cloneAsNiAv);

	return niPointLightClone;
}

// take the 7 cloeset lights that pass first switch distance checks that I personally, tested myself 
// for exacmple, switch doesent allow a candle on ato a surfcae closest 7 light list IF the surface is below a defined threshold of the light 
// (Candles generally dont light objects below it)
void LightManager::ComputeClosestLights(RE::BSLight* outLights[7], RE::BSLightingShaderProperty* p)
{
	auto* pass = p->renderPassList.head;
	if (!pass || !pass->geometry)
		return;
	auto& center = pass->geometry->worldBound.center;

	const float triRadius = pass->geometry->worldBound.radius;

	auto* ssNode = RE::BSShaderManager::State::GetSingleton().shadowSceneNode[0];
	if (!ssNode)
		return;
	auto& rt = ssNode->GetRuntimeData();
	struct Candidate
	{
		RE::BSLight* light;
		float dist;
	};
	std::vector<Candidate> candidates;
	auto gatherLights = [&](auto& container)
		{
			for (auto& l : container)
			{
				if (!l) continue;
				auto* light = l.get();
				if (!light || !light->light) continue;

				auto& pos = light->light->world.translate;
				float dx = pos.x - center.x;
				float dy = pos.y - center.y;
				float dz = pos.z - center.z;
				float distXY2;

				if (light->unk060 == 2) {

					// chandeliers shouldent have such strict z compares as they are usually high in the air and otherwise would lose
					// this check to get 7 closest lights every time.
					dz *= 0.33f;
					distXY2 = dx * dx + dy * dy + dz * dz;
				}

				else {
					distXY2 = dx * dx + dy * dy + dz * dz;
				}

				//only a sky light or something equivalent would have such a large radius and should just make it on the list
				if (light->light->radius.x >= 900) {

					distXY2 *= 0.1f;
				}
				auto lightType = static_cast<int>(light->light->fadeAmount);

				if (triRadius < globals::mediumSurfaceSize) {
					switch (lightType)
					{
					case 1:

						//block candle lights on surfaces below this threshold
						if (dz > globals::maxCandleZDistance)
							continue;
						{
							if (distXY2 > globals::maxCandleDistance * globals::maxCandleDistance) continue;
							break;
						}
					case 2:
					{
						//block chandelier lights on surfaces above or below this threshold
						if (std::abs(dz) > globals::maxChandelierZDistance)
							continue;

						if (distXY2 > globals::maxChandelierDistance * globals::maxChandelierDistance) continue;
						break;
					}
					default:

						break;
					}
				}
				candidates.push_back({ light, distXY2 });
			}
		};

	gatherLights(rt.activeLights);
	gatherLights(rt.activeShadowLights);

	std::sort(candidates.begin(), candidates.end(),
		[](const auto& a, const auto& b)
		{
			return a.dist < b.dist;
		});

	// here we enforce max light types per surface(closest), it should never really be more then 6 candles on 1 surface from 
	// everything that ive tested, skyrim lets SO MANY LIGHTS ON  a surface that DOESENT NEED TO BE, this helps ALOT
	bool isSmallSurface = (triRadius < globals::smallSurfaceSize);

	std::array<int, 4> typeCounts{}; // 1=candle, 2=chandelier

	const std::array<int, 4> typeMaxSM{7, globals::maxCandlesPerSurfaceSM, globals::maxChandeliersPerSurfaceSM, globals::maxFiresPerSurfaceSM };
	const std::array<int, 4> typeMaxM{7, globals::maxCandlesPerSurfaceM, globals::maxChandeliersPerSurfaceM, globals::maxFiresPerSurfaceM}; 

	const auto& arrayToUse = isSmallSurface ? typeMaxSM : typeMaxM;

	int outIndex = 0;

	for (int i = 0; i < static_cast<int>(candidates.size()) && outIndex < 7; i++)
	{
		auto* light = candidates[i].light;
		if (!light) {
			continue;
		}

		// 1 = candle 2 = chandelier, 3 = fire
		const auto type = light->unk060;

		if (type < 1 || type > 3)
		{
			// treat unknown types as uncategorized lights
			outLights[outIndex++] = light;
			continue;
		}

			if (typeCounts[type] >= arrayToUse[type]) {
				continue;
			}

			typeCounts[type]++;
		
		//post increment
		outLights[outIndex++] = light;
	}

	// fill remaining empty slots with nulls
	for (int i = outIndex; i < 7; i++) {
		outLights[i] = nullptr;
	}
}

 void LightManager::UpdateLightParent(RE::NiLight* light)
{
	if (!light) {
		return;
	}

	if (auto* parent = light->parent) {
		RE::NiUpdateData updateData{};
		updateData.time = 0.0f;
		updateData.flags = RE::NiUpdateData::Flag::kDirty;
		parent->UpdateTransformAndBounds(updateData);
	}
}

 RE::NiLight* LightManager::AttachLight(
	 const LightConfig& cfg,
	 RE::NiNode* a_root,
	 RE::TESObjectREFR* a_this,
	 const std::string& meshName,
	 RE::FormID refFormID,
	 bool& attachedDebugMarker)
 {
	 if (!a_root) {
		 logger::warn("AttachLight: a_root was null for ref {:08X}", refFormID);
		 return nullptr;
	 }

	 if (!a_this) {
		 logger::warn("AttachLight: a_this was null for node '{}'", meshName);
		 return nullptr;
	 }

	 auto cloneLight = cloneNiPointLight(LightData::masterNiPointLight.light.get());
	 if (!cloneLight) {
		 logger::warn("Failed to clone NiPointLight for node '{}' for ref {:08X}", meshName, refFormID);
		 return nullptr;
	 }

	 if (!attachedDebugMarker && globals::enableDebugLightBulbs) {
		 AttachDebugMarker(a_root, cloneLight);
		 attachedDebugMarker = true;
	 }

	 LightManager::attachLightUsingAttachPath(cfg, a_root, cloneLight, a_this->GetFormID());
	 LightData::setNiPointLightDataFromCfg(cloneLight, cfg, a_this->GetScale());
	 cloneLight->name = "RL" + cfg.menuName;
	 attachNiPointLightToShadowSceneNode(cloneLight, cfg, a_this);

	 return cloneLight;
 }