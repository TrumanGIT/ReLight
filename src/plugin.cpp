
#include "plugin.hpp"
#include "logger.hpp"
#include "config.h"
#include "Utility.h"
#include "menu.h"
#include "global.h"
#include "LightData.h"
#include "everyFrame.h"
#include "disableLights.h"
#include "LightAttachmentHooks.h"
#include "vanillaMenus.h"
#include "ini.h"
#include "PlayerCellChangeEvent.h"
#include "LightMerger.h"


static void MessageHandler(SKSE::MessagingInterface::Message* msg) {
    switch (msg->type) {
    case SKSE::MessagingInterface::kPostLoad:
    {
        break;
    }
    case SKSE::MessagingInterface::kSaveGame:
    {
        break;
    }
    case SKSE::MessagingInterface::kPreLoadGame:
    {
        break;
    }
    case SKSE::MessagingInterface::kPostLoadGame:
    {
    
        break;
    }
    case SKSE::MessagingInterface::kNewGame:
    {
   
        break;
    }
    case SKSE::MessagingInterface::kDataLoaded:
    {
        ini::IniParser();

        getFlickeringLightDistance();

        //cs installed dont need flicker prevention
        if (globals::islInstalled || globals::isNativeLightFlickerFixInstalled) globals::enableLightFlickerPreventionMeasures = false;

        //parse json files
        parseTemplates();

        // create master point light. must clone it or crash idk why
        LightData::masterNiPointLight = NiPointLight::NiPointLight();

        // EVENT SINK IS USED TO REINITIALIZE LIGHTS CLEANED BY THE ENGINE 
        CellChangeEvent::registerEventSink();

        // light merging runs when a cell reports fully loaded (collision ready for raycasts)
        LightMerger::RegisterEventSink();

        WeaponSheatheEventHandler::Install();

        DebugAPI_IMPL::DebugOverlayMenu::Register();
        break;
    }
    default:
        break;
    }
}

SKSEPluginLoad(const SKSE::LoadInterface* skse) {
    SKSE::Init(skse);
   setupLog(spdlog::level::info);
   logger::info("Relight Plugin is Loaded");
   SKSE::GetMessagingInterface()->RegisterListener(MessageHandler);
   UI::Register();
   hasInverseSquareLighting();
   hasNativeMeshLightFlickerFix(); 
   SKSE::AllocTrampoline(1 << 6);
   TESObjectLIGH_GenDynamic::Install();
   TESObjectLIGH_GenDynamic::MagicLightThunkInstall(); 
   ObjectReference::InstallLoad3DHooks(); 
   TESObjectREFRLoad3D::Install(); 
   PlayerCharacter_Update::Install();
   BSLightingShaderProperty_IsLightAffectingSurface::Install();
   InventoryMenu::Install(); 
   CraftingMenu::Install();
   TreeActivateHook::Install(); 
   Activate::Install(); 
   ReferenceEffect::Init::Install();
   NiLightFlickerHook::Install();
   return true;
}

