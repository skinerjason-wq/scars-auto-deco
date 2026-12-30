#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>

#include <algorithm>
#include <array>
#include <random>
#include <unordered_set>

using namespace geode::prelude;

namespace {

struct Preset {
    char const* name;
    int sections;
    int hazardRate;
    int maxHazards;
};

constexpr std::array<Preset, 10> PRESETS{{
    {"Easy", 36, 18, 1},
    {"Normal", 38, 24, 1},
    {"Hard", 40, 30, 2},
    {"Harder", 42, 38, 2},
    {"Insane", 44, 46, 2},
    {"Easy Demon", 46, 52, 3},
    {"Medium Demon", 48, 60, 3},
    {"Hard Demon", 50, 68, 4},
    {"Insane Demon", 52, 76, 4},
    {"Extreme Demon", 54, 84, 5},
}};

constexpr int FLOOR_OBJECT = 1;
constexpr int SPIKE_OBJECT = 8;
constexpr int PULSE_TRIGGER = 1009;
constexpr float GRID = 30.f;
constexpr float SECTION_WIDTH = 300.f;

ccColor3B paletteColor(int section, int tier) {
    auto hue = (section * 29 + tier * 19) % 255;
    return {
        static_cast<GLubyte>(50 + (hue * 3) % 180),
        static_cast<GLubyte>(70 + (hue * 5) % 160),
        static_cast<GLubyte>(100 + (hue * 7) % 150),
    };
}

GameObject* placeObject(LevelEditorLayer* editor, int id, float x, float y, ccColor3B color) {
    auto object = editor->createObject(id, ccp(x, y), false);
    if (object) {
        object->setObjectColor(color);
    }
    return object;
}

void generateSection(LevelEditorLayer* editor, float startX, int tier, Preset const& preset) {
    auto seed = static_cast<unsigned int>(startX * 17.f + (tier + 1) * 7919);
    std::mt19937 random(seed);
    std::uniform_int_distribution<int> roll(0, 99);

    std::unordered_set<int> excludedGroups;

    for (int section = 0; section < preset.sections; ++section) {
        auto x = startX + section * SECTION_WIDTH;
        auto color = paletteColor(section, tier);
        auto shadow = ccColor3B{
            static_cast<GLubyte>(color.r / 3),
            static_cast<GLubyte>(color.g / 3),
            static_cast<GLubyte>(color.b / 3),
        };

        for (int cell = 0; cell < 10; ++cell) {
            auto floorX = x + cell * GRID;
            placeObject(editor, FLOOR_OBJECT, floorX, 15.f, color);

            if (cell % 2 == 0) {
                placeObject(editor, FLOOR_OBJECT, floorX, -15.f, shadow);
                placeObject(editor, FLOOR_OBJECT, floorX, -45.f, shadow);
            }
        }

        auto group = editor->getNextFreeGroupID(excludedGroups);
        if (group > 0) {
            excludedGroups.insert(group);
        }

        for (int hazard = 0; hazard < preset.maxHazards; ++hazard) {
            if (roll(random) >= preset.hazardRate) {
                continue;
            }

            auto hazardX = x + 60.f + static_cast<float>(roll(random) % 7) * GRID;
            auto spike = placeObject(editor, SPIKE_OBJECT, hazardX, 45.f, color);
            if (spike && group > 0) {
                spike->addToGroup(group);
            }

            if (tier >= 5 && hazard == 0 && roll(random) < (tier - 3) * 10) {
                placeObject(editor, SPIKE_OBJECT, hazardX + GRID, 45.f, color);
            }
        }

        if (tier >= 2 && section % 2 == 0) {
            auto platformY = tier < 5
                ? 105.f
                : 135.f + static_cast<float>(roll(random) % 3) * GRID;
            auto platformX = x + 120.f;
            for (int cell = 0; cell < 3; ++cell) {
                auto platform = placeObject(editor, FLOOR_OBJECT, platformX + cell * GRID, platformY, color);
                if (platform && group > 0) {
                    platform->addToGroup(group);
                }
            }
            if (tier >= 6) {
                placeObject(editor, SPIKE_OBJECT, platformX + GRID, platformY + GRID, color);
            }
        }

        if (group > 0) {
            auto pulse = typeinfo_cast<EffectGameObject*>(
                editor->createObject(PULSE_TRIGGER, ccp(x + 15.f, -105.f), false)
            );
            if (pulse) {
                pulse->setTargetID(group);
                pulse->m_duration = .35f;
                pulse->m_fadeInDuration = .08f;
                pulse->m_holdDuration = .08f;
                pulse->m_fadeOutDuration = .19f;
                pulse->m_pulseMode = 0;
                pulse->m_pulseTargetType = 0;
                pulse->m_triggerTargetColor = color;
            }
        }
    }
}

}

class $modify(ScarsEditorUI, EditorUI) {
    bool init(LevelEditorLayer* editorLayer) {
        if (!EditorUI::init(editorLayer)) {
            return false;
        }

        auto winSize = CCDirector::sharedDirector()->getWinSize();
        auto menu = CCMenu::create();
        menu->setPosition(CCPointZero);
        menu->setID("scars-autodeco-menu"_spr);
        this->addChild(menu, 1000);

        auto sprite = CCSprite::createWithSpriteFrameName("GJ_button_01.png");
        if (!sprite) {
            sprite = CCSprite::createWithSpriteFrameName("GJ_button_02.png");
        }
        if (!sprite) {
            log::error("Could not create the Auto Deco editor button.");
            return true;
        }

        sprite->setColor({35, 190, 220});
        auto label = CCLabelBMFont::create("AUTO DECO", "bigFont.fnt");
        label->setScale(.36f);
        label->setPosition(sprite->getContentSize() / 2);
        sprite->addChild(label);

        auto button = CCMenuItemSpriteExtra::create(
            sprite,
            this,
            menu_selector(ScarsEditorUI::onAutoDeco)
        );
        button->setPosition({winSize.width - 68.f, winSize.height - 96.f});
        button->setID("scars-autodeco-generate"_spr);
        menu->addChild(button);
        return true;
    }

    void onAutoDeco(CCObject*) {
        if (!m_editorLayer) {
            FLAlertLayer::create("Scars' Auto Deco", "Open a level in the editor before generating a section.", "OK")->show();
            return;
        }

        auto configuredTier = Mod::get()->getSettingValue<int>("difficulty");
        auto tier = std::clamp(configuredTier, 0, static_cast<int>(PRESETS.size()) - 1);
        auto const& preset = PRESETS[static_cast<size_t>(tier)];
        auto startX = std::max(300.f, m_editorLayer->getLastObjectX() + 600.f);

        auto description = fmt::format(
            "Append a {} section to this level? The generated route includes layered scenery and animated pulse triggers. Save a backup first if you want to keep the level unchanged.",
            preset.name
        );

        createQuickPopup(
            "Scars' Auto Deco",
            description,
            "Cancel",
            "Generate",
            [editor = Ref<LevelEditorLayer>(m_editorLayer), startX, tier, preset](auto*, bool confirmed) {
                if (!confirmed || !editor) {
                    return;
                }

                generateSection(editor, startX, tier, preset);
                log::info("Generated a {} Auto Deco section at x={}.", preset.name, startX);
                FLAlertLayer::create("Scars' Auto Deco", "Section generated. Save the level to keep it.", "Nice!")->show();
            }
        );
    }
};
