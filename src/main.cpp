#include <Geode/Geode.hpp>
#include <Geode/modify/EditorUI.hpp>

#include <algorithm>
#include <array>
#include <random>
#include <unordered_set>
#include <vector>

using namespace geode::prelude;

namespace {

struct Preset {
    char const* name;
    int hazardRate;
    int doubleSpikeRate;
    int tripleSpikeRate;
    int platformRate;
};

struct LengthPreset {
    char const* name;
    char const* duration;
    int sections;
};

constexpr std::array<Preset, 10> PRESETS{{
    {"Easy", 16, 0, 0, 0},
    {"Normal", 24, 0, 0, 0},
    {"Hard", 32, 10, 0, 0},
    {"Harder", 40, 18, 0, 4},
    {"Insane", 48, 25, 0, 8},
    {"Easy Demon", 56, 34, 4, 10},
    {"Medium Demon", 64, 42, 8, 14},
    {"Hard Demon", 72, 50, 14, 18},
    {"Insane Demon", 78, 58, 20, 22},
    {"Extreme Demon", 84, 65, 28, 26},
}};

constexpr std::array<LengthPreset, 6> LENGTHS{{
    {"Mini", "~25 seconds", 25},
    {"Short", "~45 seconds", 45},
    {"Medium", "~90 seconds", 90},
    {"Long", "~3 minutes", 180},
    {"XL", "~5 minutes", 300},
    {"XXL", "~8 minutes", 480},
}};

constexpr int FLOOR_OBJECT = 1;
constexpr int SPIKE_OBJECT = 8;
constexpr int PULSE_TRIGGER = 1009;
constexpr float GRID = 30.f;
constexpr float SECTION_WIDTH = 300.f;

struct SectionLayout {
    float x;
    int spikeCell;
    int spikeCount;
    bool hasPlatform;
    float platformY;
    int group;
};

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

std::vector<SectionLayout> createLayout(
    LevelEditorLayer* editor,
    float startX,
    int tier,
    Preset const& preset,
    LengthPreset const& length
) {
    auto seed = static_cast<unsigned int>(startX * 17.f + (tier + 1) * 7919 + length.sections * 104729);
    std::mt19937 random(seed);
    std::uniform_int_distribution<int> roll(0, 99);
    std::unordered_set<int> excludedGroups;
    std::vector<SectionLayout> layout;
    layout.reserve(static_cast<size_t>(length.sections));

    for (int section = 0; section < length.sections; ++section) {
        auto x = startX + section * SECTION_WIDTH;
        auto safeBreak = section % 5 == 4;
        auto hasHazard = !safeBreak && roll(random) < preset.hazardRate;
        auto spikeCount = 0;
        if (hasHazard) {
            spikeCount = 1;
            if (roll(random) < preset.doubleSpikeRate) {
                spikeCount = 2;
            }
            if (spikeCount == 2 && roll(random) < preset.tripleSpikeRate) {
                spikeCount = 3;
            }
        }
        auto spikeCell = 3 + roll(random) % 4;
        auto hasPlatform = !safeBreak && tier >= 3 && roll(random) < preset.platformRate;
        auto platformY = tier < 6
            ? 105.f
            : 135.f + static_cast<float>(roll(random) % 2) * GRID;
        auto group = editor->getNextFreeGroupID(excludedGroups);
        if (group > 0) {
            excludedGroups.insert(group);
        }

        layout.push_back({x, spikeCell, spikeCount, hasPlatform, platformY, group});
    }

    return layout;
}

void generateLayout(LevelEditorLayer* editor, std::vector<SectionLayout> const& layout, int tier) {
    for (auto const& section : layout) {
        auto color = paletteColor(static_cast<int>(section.x / SECTION_WIDTH), tier);

        for (int cell = 0; cell < 10; ++cell) {
            placeObject(editor, FLOOR_OBJECT, section.x + cell * GRID, 15.f, color);
        }

        for (int spike = 0; spike < section.spikeCount; ++spike) {
            auto spikeX = section.x + (section.spikeCell + spike) * GRID;
            auto object = placeObject(editor, SPIKE_OBJECT, spikeX, 45.f, color);
            if (object && section.group > 0) {
                object->addToGroup(section.group);
            }
        }

        if (section.hasPlatform) {
            for (int cell = 0; cell < 3; ++cell) {
                auto platform = placeObject(
                    editor,
                    FLOOR_OBJECT,
                    section.x + 150.f + cell * GRID,
                    section.platformY,
                    color
                );
                if (platform && section.group > 0) {
                    platform->addToGroup(section.group);
                }
            }

            if (tier >= 7) {
                placeObject(editor, SPIKE_OBJECT, section.x + 180.f, section.platformY + GRID, color);
            }
        }
    }
}

void decorateLayout(LevelEditorLayer* editor, std::vector<SectionLayout> const& layout, int tier) {
    for (auto const& section : layout) {
        auto sectionIndex = static_cast<int>(section.x / SECTION_WIDTH);
        auto color = paletteColor(sectionIndex, tier);
        auto shadow = ccColor3B{
            static_cast<GLubyte>(color.r / 3),
            static_cast<GLubyte>(color.g / 3),
            static_cast<GLubyte>(color.b / 3),
        };

        for (int cell = 0; cell < 10; cell += 2) {
            for (int layer = 1; layer <= 2; ++layer) {
                auto object = placeObject(
                    editor,
                    FLOOR_OBJECT,
                    section.x + cell * GRID,
                    15.f - layer * GRID,
                    shadow
                );
                if (object && section.group > 0) {
                    object->addToGroup(section.group);
                }
            }
        }

        if (section.group > 0) {
            auto pulse = typeinfo_cast<EffectGameObject*>(
                editor->createObject(PULSE_TRIGGER, ccp(section.x + 15.f, 45.f), false)
            );
            if (pulse) {
                pulse->setTargetID(section.group);
                pulse->m_duration = .45f;
                pulse->m_fadeInDuration = .1f;
                pulse->m_holdDuration = .1f;
                pulse->m_fadeOutDuration = .25f;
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
        auto configuredLength = Mod::get()->getSettingValue<int>("length");
        auto lengthIndex = std::clamp(configuredLength, 0, static_cast<int>(LENGTHS.size()) - 1);
        auto const& length = LENGTHS[static_cast<size_t>(lengthIndex)];
        auto startX = std::max(0.f, m_editorLayer->getLastObjectX() + GRID);

        auto description = fmt::format(
            "Generate a {} {} layout ({}). It will append the playable route first, then add layered scenery and pulse animation. Save a backup first if you want to keep the original level unchanged.",
            preset.name,
            length.name,
            length.duration
        );

        createQuickPopup(
            "Scars' Auto Deco",
            description,
            "Cancel",
            "Generate",
            [editor = Ref<LevelEditorLayer>(m_editorLayer), startX, tier, preset, length](auto*, bool confirmed) {
                if (!confirmed || !editor) {
                    return;
                }

                auto layout = createLayout(editor, startX, tier, preset, length);
                generateLayout(editor, layout, tier);
                decorateLayout(editor, layout, tier);
                log::info(
                    "Generated a {} {} Auto Deco layout ({} sections) at x={}.",
                    preset.name,
                    length.name,
                    layout.size(),
                    startX
                );
                FLAlertLayer::create("Scars' Auto Deco", "Layout generated and decorated. Save the level to keep it.", "Nice!")->show();
            }
        );
    }
};
