#pragma once

#include "LightData.h"

// Color based light merging.
//
// Load3D:   mergeable ReLight lights are attached to their mesh node but NOT added to the
//           ShadowSceneNode. They are parked in a per cell list (Defer).
// Cell event: TESCellFullyLoadedEvent fires once the cell is attached and its collision is in
//           the bhkWorld, so raycasts work. The cell's parked lights, plus any vanilla / other
//           mod lights already in the scene for that cell, are clustered by diffuse color,
//           distance, z difference and line of sight, then placed in one pass (MergeCell).
// Late:     lights that Load3D after their cell already fired (dynamic candles, re-enabled refs)
//           attach unmerged right away (Defer). Only cells that never fire their loaded event
//           fall back to attaching unmerged after 10s (ProcessLate).
namespace LightMerger {

    void Defer(RE::TESObjectREFR* ref, RE::NiPointLight* light, const LightConfig& cfg, RE::NiNode* root);

    void MergeCell(RE::TESObjectCELL* cell);

    // call every frame from the player update hook, self throttles
    void ProcessLate(float delta);

    void RegisterEventSink();

    struct CellLoadedSink : RE::BSTEventSink<RE::TESCellFullyLoadedEvent> {
        RE::BSEventNotifyControl ProcessEvent(const RE::TESCellFullyLoadedEvent* a_event,
            RE::BSTEventSource<RE::TESCellFullyLoadedEvent>*) override;

        static CellLoadedSink* GetSingleton() {
            static CellLoadedSink singleton;
            return &singleton;
        }
    };
}
