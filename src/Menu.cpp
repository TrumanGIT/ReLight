#include "pages/attachlights_page.h"
#include "pages/settings_page.h"
#include "pages/lightmerge_page.h"
#include "pages/flickerprevention_page.h"
#include "pages/lighteditor_page.h"
#include "menu.h"

namespace logger = SKSE::log;

namespace UI {


    void Register() {
        if (!SKSEMenuFramework::IsInstalled()) return;

        SKSEMenuFramework::SetSection("ReLight");

        SKSEMenuFramework::AddSectionItem("Settings", RenderSettings);

        SKSEMenuFramework::AddSectionItem("Light Editor", RenderLightEditorLauncher);

        SKSEMenuFramework::AddSectionItem("Attach Lights", RenderAttachRemove);

        SKSEMenuFramework::AddSectionItem("Light Merge", RenderLightMergeMenu);

        SKSEMenuFramework::AddSectionItem("Light Flicker Prevention", RenderLightFlickerPreventionMenu);

        lightEditorWindow = SKSEMenuFramework::AddWindow(RenderLightEditorWindow, true);
        if (!lightEditorWindow)
            logger::error("failed to register standalone light editor window");

        SKSEMenuFramework::AddEvent(OnMenuEvent, 0);

        logger::info("registered Relights skse menu");

    }

    void OnMenuEvent(SKSEMenuFramework::Model::EventType eventType)
    {

void OnMenuEvent(SKSEMenuFramework::Model::EventType eventType)
{
    // While the standalone editor is up the main panel is hidden, so the framework treats its
    // toggle key as "open". Use that open event as the close key for the editor instead.
    if (eventType == SKSEMenuFramework::Model::EventType::kOpenMenu) {
        if (lightEditorWindow && lightEditorWindow->IsOpen.exchange(false)) {
            // hide the panel again before it renders, otherwise the launcher reopens the editor
            if (auto* main = SKSEMenuFramework::GetMainWindow())
                main->IsOpen.store(false);

            // same cleanup as closing the editor with its X button
            globals::skseMenuClosed.store(true);
        }
        return;
    }

        if (eventType == SKSEMenuFramework::Model::EventType::kCloseMenu) {
            // Don't run the menu-close cleanup while the standalone editor window is still open.
            if (!lightEditorWindow || !lightEditorWindow->IsOpen.load()) {
                logger::info("skse menu closed");
                //reset lines in playerupdate hook or they dont clear (race condition?)
                globals::skseMenuClosed.store(true);
            }
        }
    }
 
 }
