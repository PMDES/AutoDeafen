#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <Windows.h>

#include <Geode/Geode.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/GJBaseGameLayer.hpp>
#include <Geode/ui/GeodeUI.hpp>
#include <Geode/ui/BasedButtonSprite.hpp>
#include <Geode/utils/Keyboard.hpp>
#include <Geode/utils/NodeIDs.hpp>

#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

using namespace geode::prelude;

namespace {
    PlayLayer* s_activePlayLayer = nullptr;

    bool s_percentActionActive = false;
    bool s_percentTriggeredThisAttempt = false;
    WORD s_percentActionKey = 0;

    bool s_pauseActionActive = false;
    WORD s_pauseActionKey = 0;

    bool settingBool(char const* id, bool fallback) {
        if (auto* mod = Mod::get()) {
            return mod->getSettingValue<bool>(id);
        }
        return fallback;
    }

    double settingPercent(char const* id, double fallback) {
        if (auto* mod = Mod::get()) {
            auto value = mod->getSettingValue<double>(id);
            if (std::isfinite(value)) {
                value = std::round(value * 100.0) / 100.0;
                return std::clamp(value, 1.0, 100.0);
            }
        }
        return fallback;
    }

    bool autoDeafenEnabled() {
        return settingBool("enable-percentage", true);
    }

    std::optional<WORD> toVirtualKey(cocos2d::enumKeyCodes key) {
        using cocos2d::enumKeyCodes;

        switch (key) {
            case enumKeyCodes::KEY_Backspace: return VK_BACK;
            case enumKeyCodes::KEY_Tab: return VK_TAB;
            case enumKeyCodes::KEY_Clear: return VK_CLEAR;
            case enumKeyCodes::KEY_Enter:
            case enumKeyCodes::KEY_NumEnter: return VK_RETURN;
            case enumKeyCodes::KEY_Shift: return VK_SHIFT;
            case enumKeyCodes::KEY_Control: return VK_CONTROL;
            case enumKeyCodes::KEY_Alt: return VK_MENU;
            case enumKeyCodes::KEY_Pause: return VK_PAUSE;
            case enumKeyCodes::KEY_CapsLock: return VK_CAPITAL;
            case enumKeyCodes::KEY_Escape: return VK_ESCAPE;
            case enumKeyCodes::KEY_Space: return VK_SPACE;
            case enumKeyCodes::KEY_PageUp: return VK_PRIOR;
            case enumKeyCodes::KEY_PageDown: return VK_NEXT;
            case enumKeyCodes::KEY_End: return VK_END;
            case enumKeyCodes::KEY_Home: return VK_HOME;
            case enumKeyCodes::KEY_Left: return VK_LEFT;
            case enumKeyCodes::KEY_Up: return VK_UP;
            case enumKeyCodes::KEY_Right: return VK_RIGHT;
            case enumKeyCodes::KEY_Down: return VK_DOWN;
            case enumKeyCodes::KEY_Select: return VK_SELECT;
            case enumKeyCodes::KEY_Print: return VK_PRINT;
            case enumKeyCodes::KEY_Execute: return VK_EXECUTE;
            case enumKeyCodes::KEY_PrintScreen: return VK_SNAPSHOT;
            case enumKeyCodes::KEY_Insert: return VK_INSERT;
            case enumKeyCodes::KEY_Delete: return VK_DELETE;
            case enumKeyCodes::KEY_Help: return VK_HELP;
            case enumKeyCodes::KEY_LeftWindowsKey: return VK_LWIN;
            case enumKeyCodes::KEY_RightWindowsKey: return VK_RWIN;
            case enumKeyCodes::KEY_ApplicationsKey: return VK_APPS;
            case enumKeyCodes::KEY_Numlock: return VK_NUMLOCK;
            case enumKeyCodes::KEY_ScrollLock: return VK_SCROLL;
            case enumKeyCodes::KEY_LeftShift: return VK_LSHIFT;
            case enumKeyCodes::KEY_RightShift: return VK_RSHIFT;
            case enumKeyCodes::KEY_LeftControl: return VK_LCONTROL;
            case enumKeyCodes::KEY_RightContol: return VK_RCONTROL;
            case enumKeyCodes::KEY_LeftMenu: return VK_LMENU;
            case enumKeyCodes::KEY_RightMenu: return VK_RMENU;
            case enumKeyCodes::KEY_Semicolon: return VK_OEM_1;
            case enumKeyCodes::KEY_Apostrophe: return VK_OEM_7;
            case enumKeyCodes::KEY_Slash: return VK_OEM_2;
            case enumKeyCodes::KEY_OEMEqual: return VK_OEM_PLUS;
            case enumKeyCodes::KEY_OEMMinus: return VK_OEM_MINUS;
            case enumKeyCodes::KEY_LeftBracket: return VK_OEM_4;
            case enumKeyCodes::KEY_Backslash: return VK_OEM_5;
            case enumKeyCodes::KEY_RightBracket: return VK_OEM_6;
            case enumKeyCodes::KEY_GraveAccent: return VK_OEM_3;
            case enumKeyCodes::KEY_OEMComma: return VK_OEM_COMMA;
            case enumKeyCodes::KEY_OEMPeriod: return VK_OEM_PERIOD;
            default: break;
        }

        auto const value = static_cast<int>(key);
        auto const letterA = static_cast<int>(enumKeyCodes::KEY_A);
        auto const letterZ = static_cast<int>(enumKeyCodes::KEY_Z);
        if (value >= letterA && value <= letterZ) {
            return static_cast<WORD>('A' + (value - letterA));
        }

        auto const digit0 = static_cast<int>(enumKeyCodes::KEY_Zero);
        auto const digit9 = static_cast<int>(enumKeyCodes::KEY_Nine);
        if (value >= digit0 && value <= digit9) {
            return static_cast<WORD>('0' + (value - digit0));
        }

        auto const f1 = static_cast<int>(enumKeyCodes::KEY_F1);
        auto const f24 = static_cast<int>(enumKeyCodes::KEY_F24);
        if (value >= f1 && value <= f24) {
            return static_cast<WORD>(VK_F1 + (value - f1));
        }

        auto const numpad0 = static_cast<int>(enumKeyCodes::KEY_NumPad0);
        auto const numpad9 = static_cast<int>(enumKeyCodes::KEY_NumPad9);
        if (value >= numpad0 && value <= numpad9) {
            return static_cast<WORD>(VK_NUMPAD0 + (value - numpad0));
        }

        return std::nullopt;
    }

    bool hasConfiguredKeybind() {
        auto const keybinds = Mod::get()->getSettingValue<std::vector<Keybind>>("press-key");
        return !keybinds.empty();
    }

    std::optional<WORD> configuredVirtualKey() {
        auto const keybinds = Mod::get()->getSettingValue<std::vector<Keybind>>("press-key");
        if (keybinds.empty()) {
            return std::nullopt;
        }
        if (keybinds.front().modifiers != KeyboardModifier::None) {
            return std::nullopt;
        }
        return toVirtualKey(keybinds.front().key);
    }

    bool isGameForeground() {
        HWND foreground = GetForegroundWindow();
        if (!foreground) return false;

        DWORD foregroundProcess = 0;
        GetWindowThreadProcessId(foreground, &foregroundProcess);
        return foregroundProcess == GetCurrentProcessId();
    }

    bool isExtendedKey(WORD key) {
        switch (key) {
            case VK_INSERT:
            case VK_DELETE:
            case VK_HOME:
            case VK_END:
            case VK_PRIOR:
            case VK_NEXT:
            case VK_LEFT:
            case VK_UP:
            case VK_RIGHT:
            case VK_DOWN:
            case VK_NUMLOCK:
            case VK_DIVIDE:
            case VK_RCONTROL:
            case VK_RMENU:
            case VK_LWIN:
            case VK_RWIN:
            case VK_APPS:
                return true;
            default:
                return false;
        }
    }

    bool sendKeyTap(WORD key) {
        if (!isGameForeground()) {
            log::debug("Skipped automated key tap because Geometry Dash is not the foreground window");
            return false;
        }

        INPUT events[2]{};
        events[0].type = INPUT_KEYBOARD;
        events[0].ki.wVk = key;
        events[1] = events[0];
        events[1].ki.dwFlags = KEYEVENTF_KEYUP;

        if (isExtendedKey(key)) {
            events[0].ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
            events[1].ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
        }

        UINT const sent = SendInput(2, events, sizeof(INPUT));
        if (sent == 2) return true;

        INPUT release{};
        release.type = INPUT_KEYBOARD;
        release.ki.wVk = key;
        release.ki.dwFlags = KEYEVENTF_KEYUP;
        if (isExtendedKey(key)) release.ki.dwFlags |= KEYEVENTF_EXTENDEDKEY;
        SendInput(1, &release, sizeof(INPUT));

        log::warn("Windows did not accept the automated key tap (SendInput returned {})", sent);
        return false;
    }

    void firePercentAction() {
        if (s_percentTriggeredThisAttempt || !autoDeafenEnabled() || !hasConfiguredKeybind()) return;

        auto key = configuredVirtualKey();
        if (!key) {
            log::warn("The selected key is not supported as a keyboard key; choose a regular keyboard key in the mod settings");
            return;
        }

        if (sendKeyTap(*key)) {
            s_percentActionKey = *key;
            s_percentActionActive = true;
            s_percentTriggeredThisAttempt = true;
            log::debug("Percentage key action fired");
        }
    }

    void restorePercentAction() {
        if (!s_percentActionActive) return;
        sendKeyTap(s_percentActionKey);
        s_percentActionActive = false;
        s_percentActionKey = 0;
    }

    void firePauseAction() {
        if (!autoDeafenEnabled() || !s_percentActionActive ||
            s_pauseActionActive || !settingBool("pause-toggle", false)) {
            return;
        }

        auto const key = s_percentActionKey;
        if (!key) return;

        if (sendKeyTap(key)) {
            s_pauseActionKey = key;
            s_pauseActionActive = true;
            log::debug("Pause key action fired");
        }
    }

    void restorePauseAction() {
        if (!s_pauseActionActive) return;
        sendKeyTap(s_pauseActionKey);
        s_pauseActionActive = false;
        s_pauseActionKey = 0;
    }

    void checkAutoUndeafen(float percent) {
        if (!s_percentActionActive || !settingBool("enable-auto-undeafen", false)) {
            return;
        }

        auto const deafenAt = settingPercent("target-percent", 50.0);
        auto const undeafenAt = settingPercent("undeafen-percent", 75.0);

        if (undeafenAt <= deafenAt) {
            return;
        }

        if (static_cast<double>(percent) >= undeafenAt) {
            restorePauseAction();
            restorePercentAction();
            log::debug("Automatic undeafen percentage reached");
        }
    }


    void attachLayer(PlayLayer* layer) {
        if (s_activePlayLayer == layer) return;

        restorePercentAction();
        restorePauseAction();
        s_percentTriggeredThisAttempt = false;
        s_activePlayLayer = layer;
    }

    void checkPercent(PlayLayer* layer, float knownPercent = -1.f) {
        if (!autoDeafenEnabled()) return;

        bool const isStartPositionAttempt = layer->m_startPosObject != nullptr;
        bool const disallowedStartPos = isStartPositionAttempt &&
            !settingBool("enable-startpos", false);
        bool const disallowedPractice = layer->m_isPracticeMode && !isStartPositionAttempt &&
            !settingBool("enable-practice", false);
        if (disallowedStartPos || disallowedPractice) {
            restorePauseAction();
            restorePercentAction();
            return;
        }

        float percent = knownPercent >= 0.f ? knownPercent : layer->getCurrentPercent();
        percent = std::clamp(percent, 0.f, 100.f);

        // Once the deafen key has been tapped, only the optional undeafen
        // threshold is checked. Use the saved key even if the user clears or
        // changes the keybind while the attempt is active.
        if (s_percentActionActive) {
            checkAutoUndeafen(percent);
            return;
        }
        if (s_percentTriggeredThisAttempt || !hasConfiguredKeybind()) return;

        double const target = settingPercent("target-percent", 50.0);
        if (static_cast<double>(percent) >= target) {
            firePercentAction();
        }
    }
}

class $modify(PercentKeyPlayLayer, PlayLayer) {
    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);
        attachLayer(this);

        if (!autoDeafenEnabled()) {
            // If the master switch is turned off mid-attempt, undo any active
            // toggles instead of leaving the key's external state changed.
            restorePercentAction();
            restorePauseAction();
            return;
        }

        checkPercent(this);
    }

    void destroyPlayer(PlayerObject* player, GameObject* object) {
        PlayLayer::destroyPlayer(player, object);
        if (s_activePlayLayer == this) {
            restorePauseAction();
            restorePercentAction();
            // Practice Mode respawns from checkpoints without necessarily
            // calling resetLevel(), so re-arm the threshold for the respawn.
            if (this->m_isPracticeMode) {
                s_percentTriggeredThisAttempt = false;
            }
        }
    }

    void levelComplete() {
        attachLayer(this);
        // Treat the completion callback as 100% too, so a threshold of 100
        // still fires even if the last regular update was just below 100.
        checkPercent(this, 100.f);
        restorePauseAction();
        restorePercentAction();
        PlayLayer::levelComplete();
    }

    void resetLevel() {
        if (s_activePlayLayer == this) {
            // Also handles a manual restart after the percentage key fired.
            restorePercentAction();
            restorePauseAction();
            s_percentTriggeredThisAttempt = false;
        }
        PlayLayer::resetLevel();
    }

    void onQuit() {
        if (s_activePlayLayer == this) {
            restorePercentAction();
            restorePauseAction();
        }
        PlayLayer::onQuit();
        if (s_activePlayLayer == this) {
            s_activePlayLayer = nullptr;
            s_percentTriggeredThisAttempt = false;
        }
    }
};

class $modify(PercentKeyPauseLayer, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();

        // Ask the NodeIDs mod to label the game's pause-menu nodes. This lets
        // us attach to a real pause-menu button menu instead of relying only
        // on a free-floating CCMenu whose position can vary across layouts.
        NodeIDs::provideFor(this);

        if (this->getChildByID("autodeafen-pause-menu"_spr)) {
            return;
        }

        auto* logo = CCSprite::create("autodeafen-button.png"_spr);
        CCNode* buttonArtwork = logo;
        if (logo) {
            logo->setScale(0.25f);
            logo->setOpacity(255);
        } else {
            log::error("Could not load the AutoDeafen pause-menu logo sprite; using a text fallback");
            buttonArtwork = ButtonSprite::create("AD", "bigFont.fnt", "GJ_button_01.png", 0.8f);
            if (!buttonArtwork) {
                log::error("Could not create the AutoDeafen pause-menu fallback sprite");
                return;
            }
            buttonArtwork->setScale(0.55f);
        }

        auto* button = CCMenuItemSpriteExtra::create(
            buttonArtwork,
            this,
            menu_selector(PercentKeyPauseLayer::onOpenAutoDeafenSettings)
        );
        if (!button) {
            log::error("Could not create the AutoDeafen pause-menu button");
            return;
        }
        button->setID("autodeafen-settings-button"_spr);
        button->setZOrder(100000);

        // Prefer an existing left/bottom menu provided by NodeIDs. Adding the
        // button to the real pause-menu group ensures that it inherits the
        // game's own positioning and is not covered by another menu element.
        CCNode* buttonParent = this->getChildByID("left-button-menu");
        if (buttonParent && buttonParent->getChildByID("autodeafen-settings-button"_spr)) {
            return;
        }
        if (!buttonParent) {
            buttonParent = this->getChildByID("bottom-button-menu");
            if (buttonParent && buttonParent->getChildByID("autodeafen-settings-button"_spr)) {
                return;
            }
        }

        if (buttonParent) {
            buttonParent->addChild(button);
            buttonParent->setZOrder(100000);
            buttonParent->updateLayout();
            log::info("Added AutoDeafen logo to an existing left/bottom pause-menu group");
        } else {
            // Fallback: use a menu that explicitly spans the screen, with its
            // origin at the screen's lower-left. The item therefore cannot be
            // displaced by the PauseLayer's own panel/menu sizing.
            auto* fallbackMenu = CCMenu::create();
            if (!fallbackMenu) {
                log::error("Could not create the AutoDeafen pause-menu container");
                return;
            }

            auto const winSize = CCDirector::sharedDirector()->getWinSize();
            fallbackMenu->setContentSize(winSize);
            fallbackMenu->setAnchorPoint({0.f, 0.f});
            fallbackMenu->setPosition({0.f, 0.f});
            button->setPosition({48.f, 42.f});
            fallbackMenu->addChild(button);
            fallbackMenu->setID("autodeafen-pause-menu"_spr);
            fallbackMenu->setZOrder(100000);
            this->addChild(fallbackMenu, 100000);
            log::warn("PauseLayer left/bottom button menus were unavailable; using the screen-anchored bottom-left fallback");
        }

        if (s_activePlayLayer) {
            firePauseAction();
        }
    }

    void onOpenAutoDeafenSettings(CCObject*) {
        geode::openSettingsPopup(Mod::get());
    }

    void onResume(CCObject* sender) {
        PauseLayer::onResume(sender);
        // Run after the original handler so gameplay has resumed before the
        // second key tap is queued by Windows.
        if (s_activePlayLayer) {
            restorePauseAction();
        }
    }
};

// Keep user-entered float values to exactly two decimal places in the saved
// settings as well as in the runtime threshold comparisons.
$on_mod(Loaded) {
    listenForSettingChanges<double>("target-percent", [](double value) {
        auto const rounded = std::clamp(std::round(value * 100.0) / 100.0, 1.0, 100.0);
        if (std::fabs(value - rounded) > 0.000001) {
            Mod::get()->setSettingValue<double>("target-percent", rounded);
        }
    });

    listenForSettingChanges<double>("undeafen-percent", [](double value) {
        auto const rounded = std::clamp(std::round(value * 100.0) / 100.0, 1.0, 100.0);
        if (std::fabs(value - rounded) > 0.000001) {
            Mod::get()->setSettingValue<double>("undeafen-percent", rounded);
        }
    });
}
