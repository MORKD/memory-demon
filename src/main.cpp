#include <Geode/Geode.hpp>
#include <Geode/modify/EditorPauseLayer.hpp>
#include <Geode/modify/PlayLayer.hpp>
#include <Geode/modify/PauseLayer.hpp>
#include <Geode/utils/web.hpp>
#include <Geode/utils/async.hpp>
#include <Geode/loader/GameEvent.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <algorithm>
#include <sstream>
#include "core.hpp"

using namespace geode::prelude;

static bool s_showIndicator = false; // off at every game start

$on_game(Loaded) {
    listenForKeybindSettingPresses("toggle-indicator", [](Keybind const&, bool down, bool repeat, double) {
        if (down && !repeat) s_showIndicator = !s_showIndicator;
    });
}

static int setting(char const* name) {
    return static_cast<int>(Mod::get()->getSettingValue<int64_t>(name));
}

static void message(std::string const& text) {
    FLAlertLayer::create("Memory Demon", text.c_str(), "OK")->show();
}

class $modify(MemoryPauseLayer, EditorPauseLayer) {
    struct Fields {
        async::TaskHolder<web::WebResponse> request;
    };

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

    void build(std::array<uint32_t, 8> key, std::string const& source) {
        auto editor = m_editorLayer;
        if (editor->m_objects->count() > 0) {
            message("Use a new, empty level. Nothing was changed.");
            return;
        }

        core::Config config;
        config.cycles = setting("cycles");
        config.minSeconds = setting("min-seconds");
        config.maxSeconds = setting("max-seconds");
        config.length = setting("length");
        config.spacing = setting("spacing");
        config.hintPercent = setting("hint");
        config.maxSpikes = setting("max-spikes");
        config.decoHint = Mod::get()->getSettingValue<bool>("deco-hint");

        auto level = core::buildLevel(key, config);
        editor->createObjectsFromString(level.objects, true, true);

        std::string plan;
        for (auto const& slot : level.slots)
            plan += fmt::format("{} {} ", slot.x, slot.jump ? 1 : 0);
        std::string name = editor->m_level->m_levelName;
        Mod::get()->setSavedValue<std::string>("slots", plan);
        Mod::get()->setSavedValue<std::string>("level", name);
        log::info("Seed from {}: {}", source, core::seedToHex(key));

        message(fmt::format("Created using <cy>{}</c>. Save, then play.", source));
    }

    void onGenerate(CCObject*) {
        auto text = Mod::get()->getSettingValue<std::string>("seed");
        auto apiKey = Mod::get()->getSettingValue<std::string>("anu-key");

        if (!text.empty()) {
            std::array<uint32_t, 8> key;
            if (!core::parseSeed(text, key)) {
                message("The seed needs at least 64 hex characters.");
                return;
            }
            this->build(key, "your seed");
            return;
        }
        if (apiKey.empty()) {
            this->build(core::osSeed(), "system random (not quantum)");
            return;
        }

        Notification::create("Fetching quantum numbers", NotificationIcon::Loading)->show();
        auto request = web::WebRequest();
        request.header("x-api-key", apiKey);
        m_fields->request.spawn(
            request.get("https://api.quantumnumbers.anu.edu.au?length=16&type=uint16"),
            [this](web::WebResponse response) {
                std::vector<uint32_t> values;
                if (response.ok()) {
                    if (auto json = response.json()) {
                        auto root = json.unwrap();
                        if (auto data = root["data"].asArray()) {
                            for (auto& item : data.unwrap()) {
                                if (auto number = item.asUInt())
                                    values.push_back(static_cast<uint32_t>(number.unwrap()));
                            }
                        }
                    }
                }
                if (values.size() < 16) {
                    this->build(core::osSeed(), "system random (ANU request failed)");
                    return;
                }
                std::array<uint32_t, 8> key;
                for (int i = 0; i < 8; i++)
                    key[i] = (values[i * 2] << 16) | (values[i * 2 + 1] & 0xffff);
                this->build(key, "ANU quantum numbers");
            });
    }
};

// Touch button, so phones without a keyboard can use the indicator.
class $modify(MemoryGamePause, PauseLayer) {
    void customSetup() {
        PauseLayer::customSetup();
        auto menu = CCMenu::create();
        auto button = CCMenuItemSpriteExtra::create(
            ButtonSprite::create("Indicator"), this,
            menu_selector(MemoryGamePause::onIndicator));
        button->setScale(0.6f);
        button->m_baseScale = 0.6f;
        menu->addChild(button);
        menu->setPosition({ 60.f, 30.f });
        menu->setID("indicator-menu"_spr);
        this->addChild(menu, 100);
    }

    void onIndicator(CCObject*) {
        s_showIndicator = !s_showIndicator;
        Notification::create(s_showIndicator ? "Indicator on (Practice only)" : "Indicator off")->show();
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
        if (!s_showIndicator || !m_isPracticeMode ||
            name != mod->getSavedValue<std::string>("level")) {
            label->setVisible(false);
            return;
        }

        float x = m_player1->getPositionX();
        std::istringstream plan(mod->getSavedValue<std::string>("slots"));
        int slotX = 0, jump = 0;
        while (plan >> slotX >> jump) {
            if (slotX + core::UNIT > x) break;
        }
        float blocks = (slotX - x) / core::UNIT;
        if (!plan || blocks > 14.f) {
            label->setVisible(false);
            return;
        }

        auto line = fmt::format("{}  {:.1f}", jump ? "JUMP" : "STAY", std::max(blocks, 0.f));
        label->setString(line.c_str());
        label->setColor(jump ? ccColor3B{80, 255, 80} : ccColor3B{255, 90, 90});
        label->setVisible(true);
    }
};
