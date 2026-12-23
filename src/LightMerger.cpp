#include "LightMerger.h"
#include "LightManager.h"
#include "global.h"
#include "raycast.h"
#include "logger.hpp"

#include <chrono>

namespace {

    using Clock = std::chrono::steady_clock;

    // diffuse channels within 3 of each other on the 0-255 scale
    constexpr float kColorTolerance = 3.0f / 255.0f;

    // late lights merge once their cell has had no new lights for this long
    constexpr auto kLateQuietPeriod = std::chrono::milliseconds(500);

    // if a cell never fires its loaded event, attach its lights unmerged after this long
    constexpr auto kFallbackTimeout = std::chrono::seconds(10);

    // no ref stored. the light knows its own world position and its owner via GetUserData
    struct DeferredLight {
        RE::NiPointer<RE::NiPointLight> light;
        LightConfig cfg;
    };

    struct CellBucket {
        std::vector<DeferredLight> lights;
        Clock::time_point firstQueued;
        Clock::time_point lastQueued;
    };

    std::mutex g_mutex;
    std::unordered_map<RE::FormID, CellBucket> g_deferred;   // cell id -> parked lights
    std::unordered_set<RE::FormID> g_firedCells;              // cells whose loaded event already fired

    struct Candidate {
        RE::NiPointer<RE::NiPointLight> light;
        RE::NiPoint3 pos;        // light world position (flame / attach point), not the ref origin
        RE::NiColor color;
        bool shadow = false;
        bool owned = false;      // ReLight light parked by Defer, not yet in the scene
        LightConfig cfg{};       // only valid when owned
    };

    bool ColorsMatch(const RE::NiColor& a, const RE::NiColor& b)
    {
        return std::abs(a.red - b.red) <= kColorTolerance &&
               std::abs(a.green - b.green) <= kColorTolerance &&
               std::abs(a.blue - b.blue) <= kColorTolerance;
    }

    bool HasIncreasedDistance(const Candidate& c)
    {
        return c.owned && LightData::HasRelightFlag(c.cfg.flags, RELIGHT_FLAGS::kIncreasedMergeDistance);
    }

    RE::TESObjectREFR* FindOwnerRef(RE::NiAVObject* obj)
    {
        for (auto* cur = obj; cur; cur = cur->parent) {
            if (auto* ref = cur->GetUserData()) return ref;
        }
        return nullptr;
    }

    bool IsMergeableForeignRef(RE::TESObjectREFR* ref)
    {
        if (!ref || ref->IsDisabled() || ref->IsDeleted()) return false;
        if (ref->Is(RE::FormType::ActorCharacter)) return false;

        auto* base = ref->GetBaseObject();
        if (!base) return false;

        // moving or short lived things
        if (base->Is(RE::FormType::NPC, RE::FormType::Projectile, RE::FormType::Hazard, RE::FormType::Explosion))
            return false;

        return true;
    }
     
    // vanilla and other mod lights already in the scene that belong to refs in this cell
    void GatherForeignLights(RE::TESObjectCELL* cell, std::vector<Candidate>& out)
    {
        if (!globals::mergeNonRelightLights) return;

        auto* ssNode = RE::BSShaderManager::State::GetSingleton().shadowSceneNode[0];
        if (!ssNode) return;

        auto& rt = ssNode->GetRuntimeData();

        auto gather = [&](auto& list, bool shadow) {
            const bool allowed = shadow ? globals::enableShadowLightMerging : globals::enableLightMerging;
            if (!allowed) return;

            for (auto& bsLight : list) {
                if (!bsLight || !bsLight->light) continue;

                auto* pt = netimmerse_cast<RE::NiPointLight*>(bsLight->light.get());
                if (!pt) continue;

                // ReLight lights ("RL") were already handled through Defer or opted out of merging
                const std::string_view name = pt->name.c_str() ? pt->name.c_str() : "";
                if (name.size() >= 2 && name[0] == 'R' && name[1] == 'L') continue;

                // 4 = torches / magic lights, 5 = attached lights. never merge those
                if (pt->fadeAmount == 4.0f || pt->fadeAmount == 5.0f) continue;

                // honor NoMerging on configs for plugin lights
                auto& lrt = pt->GetLightRuntimeData();
                if (auto it = LightData::configIDToJsonCfg.find(lrt.unk138); it != LightData::configIDToJsonCfg.end()) {
                    if (LightData::HasRelightFlag(it->second.flags, RELIGHT_FLAGS::kNoMerging)) continue;
                }

                auto* ref = FindOwnerRef(pt);
                if (!IsMergeableForeignRef(ref) || ref->GetParentCell() != cell) continue;

                Candidate c;
                c.light = RE::NiPointer<RE::NiPointLight>(pt);
                c.pos = pt->world.translate;
                c.color = lrt.diffuse;
                c.shadow = shadow;
                c.owned = false;
                out.push_back(std::move(c));
            }
        };

        gather(rt.activeLights, false);
        gather(rt.activeShadowLights, true);
    }

    // only the light that ends up in the scene needs its ref, and only once
    bool FillPendingForSurvivor(LightManager::PendingMerge& p, const RE::NiPointer<RE::NiPointLight>& light, const LightConfig& cfg)
    {
        auto* ref = light ? FindOwnerRef(light.get()) : nullptr;
        if (!ref) return false;

        auto* root = ref->Get3D();
        p.refA = ref->GetHandle();
        p.refARoot = root ? root->AsNode() : nullptr;
        p.light = light;
        p.winningConfig = cfg;
        p.refALightName = cfg.menuName;
        return true;
    }

    void AttachUnmerged(const RE::NiPointer<RE::NiPointLight>& light, const LightConfig& cfg)
    {
        LightManager::PendingMerge p;
        if (FillPendingForSurvivor(p, light, cfg)) {
            LightManager::finalizeMerge(p, {});
        }
    }

    void ResolveCluster(std::vector<Candidate>& cands, const std::vector<size_t>& cluster, RE::ShadowSceneNode* ssNode, bool& removedForeign)
    {
        // pick the survivor. prefer a light ReLight owns (we can move it and scale it),
        // the largest radius config wins. otherwise keep the brightest foreign light in place.
        size_t survivor = cluster.front();
        bool haveOwned = false;

        for (auto idx : cluster) {
            const auto& c = cands[idx];
            if (c.owned) {
                if (!haveOwned || c.cfg.radius > cands[survivor].cfg.radius) survivor = idx;
                haveOwned = true;
            }
            else if (!haveOwned && c.light->fade > cands[survivor].light->fade) {
                survivor = idx;
            }
        }

        std::vector<RE::NiPoint3> others;
        for (auto idx : cluster) {
            if (idx == survivor) continue;
            auto& c = cands[idx];
            others.push_back(c.pos);

            if (c.owned) {
                // never entered the scene, just pull it off the mesh so reinitialize doesnt re add it
                if (auto* parent = c.light->parent) parent->DetachChild(c.light.get());
            }
            else if (ssNode) {
                ssNode->RemoveLight(c.light.get());
                removedForeign = true;
            }
        }

        auto& s = cands[survivor];

        if (s.owned) {
            // finalizeMerge moves the light to the geometric median of all members, scales fade
            // and radius by member count and adds it to the ShadowSceneNode
            LightManager::PendingMerge p;
            if (FillPendingForSurvivor(p, s.light, s.cfg)) {
                LightManager::finalizeMerge(p, others);
            }
        }
        // a foreign survivor stays exactly where the engine put it, its fade gets reset by the
        // vanilla flicker update anyway so we dont scale it

        logger::debug("[LightMerge] merged {} lights, survivor {} ({})",
            cluster.size(), s.light->name.c_str(), s.owned ? "relight" : "foreign");
    }

    void MergeLights(std::vector<DeferredLight>&& deferred, RE::TESObjectCELL* cell, bool includeForeign)
    {
        std::vector<Candidate> cands;
        cands.reserve(deferred.size());

        for (auto& d : deferred) {
            // no parent = its mesh unloaded before the cell finished, nothing to place
            if (!d.light || !d.light->parent) continue;

            Candidate c;
            c.light = d.light;
            c.pos = d.light->world.translate;
            c.color = d.light->GetLightRuntimeData().diffuse;
            c.shadow = d.cfg.shadowLight;
            c.owned = true;
            c.cfg = d.cfg;
            cands.push_back(std::move(c));
        }

        if (cands.empty()) return;

        if (includeForeign) GatherForeignLights(cell, cands);

        auto* world = cell ? cell->GetbhkWorld() : nullptr;
        auto* ssNode = RE::BSShaderManager::State::GetSingleton().shadowSceneNode[0];

        std::vector<bool> used(cands.size(), false);
        bool removedForeign = false;
        const size_t maxLights = static_cast<size_t>(std::max(globals::lightMergeMaxLights, 1));

        for (size_t i = 0; i < cands.size(); ++i) {
            if (used[i]) continue;
            used[i] = true;

            const auto& seed = cands[i];
            std::vector<size_t> cluster{ i };

            for (size_t j = i + 1; j < cands.size() && cluster.size() < maxLights; ++j) {
                if (used[j]) continue;
                const auto& other = cands[j];

                // shadow lights only merge with shadow lights, keeps the shadow budget sane
                if (seed.shadow != other.shadow) continue;

                // compare against the seed only so A~B~C chains cant drift in color
                if (!ColorsMatch(seed.color, other.color)) continue;

                const bool increased = HasIncreasedDistance(seed) || HasIncreasedDistance(other);

                const float maxDist = increased
                    ? globals::lightMergeSeekingDistance
                    : (seed.shadow ? globals::shadowLightMergeDistance : globals::lightMergeDistance);

                const float maxZ = increased ? globals::fMaxZDiffToMergeIncreased : globals::fMaxZDiffToMerge;

                if (seed.pos.GetDistance(other.pos) > maxDist) continue;
                if (std::abs(seed.pos.z - other.pos.z) > maxZ) continue;

                if (world && raycast::HasAnythingBetween(world, seed.pos, other.pos)) continue;

                cluster.push_back(j);
                used[j] = true;
            }

            if (cluster.size() == 1) {
                // nothing to merge with. owned lights still need to enter the scene,
                // foreign lights are already in it
                if (seed.owned) {
                    AttachUnmerged(seed.light, seed.cfg);
                }
                continue;
            }

            // a cluster of only foreign lights still gets reduced, that is the point of
            // merging vanilla lights
            ResolveCluster(cands, cluster, ssNode, removedForeign);
        }

        if (removedForeign) LightData::triLightCacheGeneration.fetch_add(1);
    }

    std::vector<DeferredLight> TakeBucket(RE::FormID cellID)
    {
        std::vector<DeferredLight> out;
        if (auto it = g_deferred.find(cellID); it != g_deferred.end()) {
            out = std::move(it->second.lights);
            g_deferred.erase(it);
        }
        return out;
    }
}

namespace LightMerger {

    void Defer(RE::TESObjectREFR* ref, RE::NiPointLight* light, const LightConfig& cfg, RE::NiNode* root)
    {
        if (!ref || !light) return;

        auto* cell = ref->GetParentCell();

        LightManager::attachLightUsingAttachPath(cfg, root, light, ref->GetFormID());

        // fill in color now so clustering can compare diffuse values directly
        LightData::setNiPointLightDataFromCfg(light, cfg, ref->GetScale());
        // no "RL" name until finalizeMerge: reinitializeLightsWithinRange re adds any RL light it
        // finds on a mesh, which would add parked lights early and survivors twice

        if (!cell) {
            AttachUnmerged(RE::NiPointer<RE::NiPointLight>(light), cfg);
            return;
        }

        const auto cellID = cell->GetFormID();
        const auto now = Clock::now();

        std::scoped_lock lock(g_mutex);

        // a cell that is loading again (not attached yet) must wait for its event again
        if (!cell->IsAttached()) g_firedCells.erase(cellID);

        auto& bucket = g_deferred[cellID];
        if (bucket.lights.empty()) bucket.firstQueued = now;
        bucket.lastQueued = now;
        bucket.lights.push_back({ RE::NiPointer<RE::NiPointLight>(light), cfg });
    }

    void MergeCell(RE::TESObjectCELL* cell)
    {
        if (!cell) return;

        std::vector<DeferredLight> lights;
        {
            std::scoped_lock lock(g_mutex);
            g_firedCells.insert(cell->GetFormID());
            lights = TakeBucket(cell->GetFormID());
        }

        logger::debug("[LightMerge] cell {:08X} loaded, {} relight lights to place", cell->GetFormID(), lights.size());

        MergeLights(std::move(lights), cell, true);
    }

    void ProcessLate(float delta)
    {
        static float timer = 0.0f;
        timer += delta;
        if (timer < 0.25f) return;
        timer = 0.0f;

        const auto now = Clock::now();

        struct Work {
            RE::FormID cellID;
            std::vector<DeferredLight> lights;
            bool merge;
        };
        std::vector<Work> work;

        {
            std::scoped_lock lock(g_mutex);

            for (auto it = g_deferred.begin(); it != g_deferred.end();) {
                const auto cellID = it->first;
                auto& bucket = it->second;

                const bool fired = g_firedCells.contains(cellID);

                if (fired && now - bucket.lastQueued >= kLateQuietPeriod) {
                    work.push_back({ cellID, std::move(bucket.lights), true });
                    it = g_deferred.erase(it);
                    continue;
                }

                // safety net, event never came for this cell. dont leave lights dark forever
                if (!fired && now - bucket.firstQueued >= kFallbackTimeout) {
                    logger::warn("[LightMerge] cell {:08X} never reported loaded, attaching {} lights unmerged",
                        cellID, bucket.lights.size());
                    work.push_back({ cellID, std::move(bucket.lights), false });
                    it = g_deferred.erase(it);
                    continue;
                }

                ++it;
            }
        }

        for (auto& w : work) {
            if (w.merge) {
                auto* cell = RE::TESForm::LookupByID<RE::TESObjectCELL>(w.cellID);
                // late lights only merge among themselves, foreign lights in this cell were
                // already handled when the cell fired
                MergeLights(std::move(w.lights), cell, false);
            }
            else {
                for (auto& d : w.lights) AttachUnmerged(d.light, d.cfg);
            }
        }
    }

    RE::BSEventNotifyControl CellLoadedSink::ProcessEvent(const RE::TESCellFullyLoadedEvent* a_event,
        RE::BSTEventSource<RE::TESCellFullyLoadedEvent>*)
    {
        if (a_event && a_event->cell) {
            MergeCell(a_event->cell);
        }
        return RE::BSEventNotifyControl::kContinue;
    }

    void RegisterEventSink()
    {
        if (auto* holder = RE::ScriptEventSourceHolder::GetSingleton()) {
            holder->AddEventSink<RE::TESCellFullyLoadedEvent>(CellLoadedSink::GetSingleton());
            logger::info("TESCellFullyLoadedEvent sink registered");
        }
    }
}
