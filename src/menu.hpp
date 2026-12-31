#pragma once
// The screen's menu, worked with three keys (config.hpp menuKeys): Down goes
// to the next row (Up, where a key has it, to the one before), OK opens or
// changes the row, Back goes back. A pure state machine: the app turns its
// effects into settings, the mixer and the backlight; tests/ run it on a PC.
#include "config.hpp"
#include <string>
#include <vector>

namespace menu {
enum class Item { Speaker, Mic, Brightness, Theme, Language, Network, Sip, Log, About, Restart, ShutDown, Exit };
enum class Page { Main, Edit, Info, Confirm };

struct Effect {
    enum class Kind { None, Close, Preview, Save, Restart, ShutDown };
    Kind kind = Kind::None;
    Item item = Item::Exit;
    int value = 0;           // Preview, Save of a number
    std::string text;        // Save of a choice ("classic", "en")
};

class Menu {
public:
    static const std::vector<Item>& items() {
        static const std::vector<Item> list = {Item::Speaker, Item::Mic, Item::Brightness, Item::Theme, Item::Language,
                                               Item::Network, Item::Sip, Item::Log, Item::About,
                                               Item::Restart, Item::ShutDown, Item::Exit};
        return list;
    }
    static bool isNumber(Item item) { return item == Item::Speaker || item == Item::Mic || item == Item::Brightness; }
    static bool isInfo(Item item) { return item == Item::Network || item == Item::Sip || item == Item::Log || item == Item::About; }

    void open(const config::Settings& settings) {
        settings_ = settings;
        page_ = Page::Main;
        row_ = 0;
        scroll_ = 0;
        open_ = true;
    }
    void close() { open_ = false; }
    bool isOpen() const { return open_; }
    void updateSettings(const config::Settings& settings) { if (page_ != Page::Edit) settings_ = settings; }

    Effect key(config::KeyAction::Type type, size_t infoRows = 0) {
        using T = config::KeyAction::Type;
        Effect effect;
        if (!open_) return effect;
        const Item item = items()[row_];
        switch (page_) {
        case Page::Main:
            if (type == T::MenuDown) row_ = (row_ + 1) % items().size();
            else if (type == T::MenuUp) row_ = (row_ + items().size() - 1) % items().size();
            else if (type == T::MenuBack) { open_ = false; effect.kind = Effect::Kind::Close; }
            else if (type == T::MenuOk) {
                if (isNumber(item)) { page_ = Page::Edit; editValue_ = value(item); }
                else if (isInfo(item)) { page_ = Page::Info; scroll_ = 0; }
                else if (item == Item::Restart || item == Item::ShutDown) page_ = Page::Confirm;
                else if (item == Item::Exit) { open_ = false; effect.kind = Effect::Kind::Close; }
                else if (item == Item::Theme) {
                    settings_.theme = settings_.theme == "classic" ? "modern" : "classic";
                    effect = {Effect::Kind::Save, item, 0, settings_.theme};
                } else if (item == Item::Language) {
                    settings_.language = settings_.language == "fa" ? "en" : "fa";
                    effect = {Effect::Kind::Save, item, 0, settings_.language};
                }
            }
            break;
        case Page::Edit: {
            const int low = item == Item::Brightness ? 10 : 0;
            if (type == T::MenuDown) editValue_ = editValue_ >= 100 ? low : std::min(100, editValue_ + 10);
            else if (type == T::MenuUp) editValue_ = editValue_ <= low ? 100 : std::max(low, editValue_ - 10);
            if (type == T::MenuDown || type == T::MenuUp) effect = {Effect::Kind::Preview, item, editValue_, {}};
            else if (type == T::MenuOk) {
                setValue(item, editValue_);
                page_ = Page::Main;
                effect = {Effect::Kind::Save, item, editValue_, {}};
            } else if (type == T::MenuBack) {
                page_ = Page::Main;
                effect = {Effect::Kind::Preview, item, value(item), {}};   // back to the saved value
            }
            break;
        }
        case Page::Info:
            if (type == T::MenuDown && infoRows > kInfoRows) scroll_ = scroll_ + kInfoRows >= infoRows ? 0 : scroll_ + 1;
            else if (type == T::MenuUp && scroll_ > 0) --scroll_;
            else if (type == T::MenuOk || type == T::MenuBack) page_ = Page::Main;
            break;
        case Page::Confirm:
            if (type == T::MenuOk) effect.kind = item == Item::Restart ? Effect::Kind::Restart : Effect::Kind::ShutDown;
            else if (type == T::MenuBack || type == T::MenuDown || type == T::MenuUp) page_ = Page::Main;
            break;
        }
        return effect;
    }

    Page page() const { return page_; }
    size_t row() const { return row_; }
    Item item() const { return items()[row_]; }
    int editValue() const { return editValue_; }
    size_t scroll() const { return scroll_; }
    const config::Settings& settings() const { return settings_; }
    int value(Item item) const {
        switch (item) {
        case Item::Speaker: return settings_.speakerVolume;
        case Item::Mic: return settings_.micVolume;
        case Item::Brightness: return settings_.brightness;
        default: return 0;
        }
    }
    static constexpr size_t kInfoRows = 5;   // rows of an info page on the screen

private:
    void setValue(Item item, int v) {
        if (item == Item::Speaker) settings_.speakerVolume = v;
        else if (item == Item::Mic) settings_.micVolume = v;
        else if (item == Item::Brightness) settings_.brightness = v;
    }
    config::Settings settings_;
    Page page_ = Page::Main;
    size_t row_ = 0, scroll_ = 0;
    int editValue_ = 0;
    bool open_ = false;
};
}
