#include <Geode/Geode.hpp>
#include <Geode/modify/EditorPauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/loader/GameEvent.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <algorithm>
#include "core.hpp"

using namespace geode::prelude;

static bool s_showIndicator = false; // off at every game start

$on_game(Loaded) {
    listenForKeybindSettingPresses("toggle-indicator", [](Keybind const&, bool down, bool repeat, double) {
        if (down && !repeat) s_showIndicator = !s_showIndicator;
    });
}

class $modify(MemoryPauseLayer, EditorPauseLayer) {
    void customSetup() {
        EditorPauseLayer::customSetup();

        auto menu = CCMenu::create();
        auto button = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Memory"), this,
            menu_selector(MemoryPauseLayer::onGenerate));
        menu->addChild(button);
        menu->setPosition({ CCDirector::get()->getWinSize().width / 2.f, 30.f });
        menu->setID("memory-menu"_spr);
        this->addChild(menu, 100);
    }

    void onGenerate(CCObject*) {
        auto editor = m_editorLayer;
        if (editor->m_objects->count() > 0) {
            FLAlertLayer::create("Memory Demon",
                "Use a new, empty level. Nothing was changed.", "OK")->show();
            return;
        }

        auto mod = Mod::get();
        int length = static_cast<int>(mod->getSettingValue<int64_t>("length"));
        int spacing = static_cast<int>(mod->getSettingValue<int64_t>("spacing"));
        int hint = static_cast<int>(mod->getSettingValue<int64_t>("hint"));
        auto text = mod->getSettingValue<std::string>("seed");

        std::array<uint32_t, 8> key;
        std::string source = "your seed";
        if (text.empty()) {
            key = core::osSeed();
            source = "system random";
        } else if (!core::parseSeed(text, key)) {
            FLAlertLayer::create("Memory Demon",
                "The seed needs at least 64 hex characters.", "OK")->show();
            return;
        }

        auto plan = core::makePlan(key, length);
        editor->createObjectsFromString(core::levelObjects(plan, spacing, hint), true, true);

        std::string bits;
        for (bool jump : plan) bits += jump ? '1' : '0';
        std::string name = editor->m_level->m_levelName;
        mod->setSavedValue<std::string>("plan", bits);
        mod->setSavedValue<std::string>("level", name);
        mod->setSavedValue<int64_t>("plan-spacing", spacing);
        log::info("Generated {} slots from {}. Seed: {}", length, source, core::seedToHex(key));

        FLAlertLayer::create("Memory Demon",
            "Created. Save the level, then play it in <cg>Practice</c> to use the indicator.",
            "OK")->show();
    }
};

class $modify(PlayLayer) {
    void postUpdate(float dt) {
        PlayLayer::postUpdate(dt);

        auto label = static_cast<CCLabelBMFont*>(this->getChildByID("indicator"_spr));
        if (!label) {
            label = CCLabelBMFont::create("", "bigFont.fnt");
            label->setID("indicator"_spr);
            auto size = CCDirector::get()->getWinSize();
            label->setPosition({ size.width / 2.f, size.height - 45.f });
            label->setScale(0.6f);
            this->addChild(label, 1000);
        }

        // Practice mode only, so it can never count towards verifying the level.
        auto mod = Mod::get();
        std::string name = m_level->m_levelName;
        auto bits = mod->getSavedValue<std::string>("plan");
        if (!s_showIndicator || !m_isPracticeMode || bits.empty() ||
            name != mod->getSavedValue<std::string>("level")) {
            label->setVisible(false);
            return;
        }

        int spacing = static_cast<int>(mod->getSavedValue<int64_t>("plan-spacing", 8));
        float x = m_player1->getPositionX();
        // First slot whose spike is not yet fully behind the cube.
        float passed = (x - core::FIRST_X - core::UNIT) / (spacing * core::UNIT);
        int next = x < core::FIRST_X + core::UNIT ? 0 : static_cast<int>(passed) + 1;
        if (next >= static_cast<int>(bits.size())) {
            label->setVisible(false);
            return;
        }

        float blocks = (core::slotX(next, spacing) - x) / core::UNIT;
        auto line = fmt::format("{}/{}  {}  {:.1f}", next + 1, bits.size(),
            bits[next] == '1' ? "JUMP" : "STAY", std::max(blocks, 0.f));
        label->setString(line.c_str());
        label->setColor(bits[next] == '1' ? ccColor3B{80, 255, 80} : ccColor3B{255, 90, 90});
        label->setVisible(true);
    }
};
