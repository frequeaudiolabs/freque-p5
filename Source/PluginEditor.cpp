#include "PluginEditor.h"
// 日本語の文字列は、必ず U8("…") で包む（包まないと JUCE が UTF-8 として読まず、文字化けする）
static inline juce::String U8(const char* s) { return juce::String::fromUTF8(s); }

namespace { constexpr int kCell = 66, kKnobH = 80, kToggleH = 26, kComboH = 50, kPad = 10, kHead = 22, kCols = 4, kTop = 64; }

P5Editor::P5Editor(P5Processor& p) : AudioProcessorEditor(&p), proc(p) {
    setLookAndFeel(&laf);
    laf.setColour(juce::ResizableWindow::backgroundColourId, juce::Colour(0xff161616));
    laf.setColour(juce::Slider::rotarySliderFillColourId, juce::Colour(0xffe0a030));
    laf.setColour(juce::Slider::thumbColourId, juce::Colour(0xffe0a030));
    laf.setColour(juce::ToggleButton::tickColourId, juce::Colour(0xffe0a030));
    juce::StringArray order; std::map<juce::String, Group*> byName;
    for (auto& d : p5::defs()) {
        if (!byName.count(d.group)) { auto g = std::make_unique<Group>(); g->name = d.group; g->box.setText(d.group); addAndMakeVisible(g->box); byName[d.group] = g.get(); groups.push_back(std::move(g)); }
        auto c = std::make_unique<Ctl>(); c->d = &d; c->label.setText(juce::String(d.id).replace("_", " "), juce::dontSendNotification);
        c->label.setJustificationType(juce::Justification::centred); c->label.setFont(juce::FontOptions(10.5f)); addAndMakeVisible(c->label);
        auto* g = byName[d.group];
        if (d.kind == p5::kInt) {
            c->s = std::make_unique<juce::Slider>(juce::Slider::RotaryVerticalDrag, juce::Slider::TextBoxBelow);
            c->s->setTextBoxStyle(juce::Slider::TextBoxBelow, false, 46, 14); c->s->setNumDecimalPlacesToDisplay(0); addAndMakeVisible(*c->s);
            c->sa = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(proc.apvts, d.id, *c->s); g->knobs.push_back(c.get());
        } else if (d.kind == p5::kBool) {
            c->t = std::make_unique<juce::ToggleButton>(); c->t->setButtonText(juce::String(d.id).replace("_", " ")); addAndMakeVisible(*c->t);
            c->ba = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(proc.apvts, d.id, *c->t); g->toggles.push_back(c.get()); c->label.setVisible(false);
        } else {
            c->c = std::make_unique<juce::ComboBox>(); c->c->addItemList(p5::choicesFor(d.id), 1); addAndMakeVisible(*c->c);
            c->ca = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(proc.apvts, d.id, *c->c); g->combos.push_back(c.get());
        }
        ctls.push_back(std::move(c));
    }
    for (auto& g : groups) {                          // 各グループの大きさ
        const int kn = (int) g->knobs.size(), rows = (kn + kCols - 1) / kCols, tg = ((int) g->toggles.size() + 1) / 2;
        g->w = kCols * kCell + 2 * kPad; g->h = kHead + rows * kKnobH + tg * kToggleH + (int) g->combos.size() * kComboH + kPad;
    }
    nameBox.setInputRestrictions(20); nameBox.setFont(juce::FontOptions(18.f)); nameBox.setColour(juce::TextEditor::textColourId, juce::Colour(0xffe0a030));
    nameBox.onTextChange = [this] { proc.setPatchName(nameBox.getText()); };
    addAndMakeVisible(nameBox); addAndMakeVisible(bankBox); addAndMakeVisible(prev); addAndMakeVisible(next); addAndMakeVisible(load); addAndMakeVisible(save);
    addAndMakeVisible(eight); addAndMakeVisible(master); addAndMakeVisible(masterLab); addAndMakeVisible(status);
    master.setSliderStyle(juce::Slider::LinearHorizontal); master.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    eightA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(proc.apvts, "POLY8", eight);
    masterA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(proc.apvts, "MASTER", master);
    status.setFont(juce::FontOptions(11.f)); status.setColour(juce::Label::textColourId, juce::Colours::grey);
    if (proc.slotIndex() < 0) status.setText(U8("同時に立ち上げられる数(16)をこえています。このプラグインは音が出ません。"), juce::dontSendNotification);
    bankBox.onChange = [this] { choose(bankBox.getSelectedItemIndex()); };
    prev.onClick = [this] { if (!proc.bank.empty()) choose((proc.bankIndex + (int) proc.bank.size() - 1) % (int) proc.bank.size()); };
    next.onClick = [this] { if (!proc.bank.empty()) choose((proc.bankIndex + 1) % (int) proc.bank.size()); };
    load.onClick = [this] {
        chooser = std::make_unique<juce::FileChooser>(U8("Prophet-5 の .syx を選ぶ"), juce::File(), "*.syx");
        chooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this](const juce::FileChooser& fc) {
            auto f = fc.getResult(); if (!f.existsAsFile()) return;
            const int n = proc.loadSyx(f);
            if (!n) { status.setText(U8("音色が見つかりませんでした（Prophet-5 Rev4 のsyxを選んでください）"), juce::dontSendNotification); return; }
            refreshBank(); status.setText(juce::String(n) + U8(" 音を読み込みました"), juce::dontSendNotification); choose(0);
        });
    };
    save.onClick = [this] {
        chooser = std::make_unique<juce::FileChooser>(U8("いまの音を .syx で保存"), juce::File(proc.currentName() + ".syx"), "*.syx");
        chooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [this](const juce::FileChooser& fc) {
            auto f = fc.getResult(); if (f == juce::File()) return;
            const int i = juce::jmax(0, proc.bankIndex); auto bytes = p5::encode(proc.currentPatch(), (uint8_t) ((i / 40) % 5), (uint8_t) (i % 40));
            f.withFileExtension("syx").replaceWithData(bytes.data(), bytes.size()); status.setText(U8("保存しました"), juce::dontSendNotification);
        });
    };
    proc.onPatchChanged = [this] { refreshName(); };
    refreshBank(); refreshName();
    // 高さは、グループを並べた結果にぴったり合わせる（余白があると、DAW の再生ボタンなどを隠してしまうため）
    const int width = 4 * (4 * kCell + 2 * kPad + 8) + 24;
    int hx = 10, hy = kTop + 12, hrow = 0; const int W = width - 20;
    for (auto& g : groups) { if (hx + g->w > 10 + W) { hx = 10; hy += hrow + 8; hrow = 0; } hx += g->w + 8; hrow = std::max(hrow, g->h); }
    setSize(width, hy + hrow + 10);
}
P5Editor::~P5Editor() { proc.onPatchChanged = nullptr; setLookAndFeel(nullptr); }
void P5Editor::refreshBank() {
    bankBox.clear(juce::dontSendNotification);
    for (size_t i = 0; i < proc.bank.size(); ++i) bankBox.addItem(juce::String((int) i + 1).paddedLeft('0', 3) + "  " + proc.bank[i].name(), (int) i + 1);
    if (proc.bankIndex >= 0) bankBox.setSelectedItemIndex(proc.bankIndex, juce::dontSendNotification);
}
void P5Editor::refreshName() { nameBox.setText(proc.currentName(), false); if (proc.bankIndex >= 0 && proc.bankIndex < (int) proc.bank.size()) bankBox.setSelectedItemIndex(proc.bankIndex, juce::dontSendNotification); }
void P5Editor::choose(int i) {
    if (i < 0 || i >= (int) proc.bank.size()) return;
    proc.bankIndex = i; proc.applyPatch(proc.bank[(size_t) i]);
}
void P5Editor::paint(juce::Graphics& g) { g.fillAll(juce::Colour(0xff161616)); g.setColour(juce::Colour(0xffe0a030)); g.fillRect(0, 0, getWidth(), 4); }
void P5Editor::resized() {
    auto r = getLocalBounds().reduced(10); r.removeFromTop(4);
    auto top = r.removeFromTop(kTop - 14);
    nameBox.setBounds(top.removeFromLeft(220).withHeight(30)); top.removeFromLeft(6);
    prev.setBounds(top.removeFromLeft(30).withHeight(30)); bankBox.setBounds(top.removeFromLeft(240).withHeight(30)); next.setBounds(top.removeFromLeft(30).withHeight(30)); top.removeFromLeft(8);
    load.setBounds(top.removeFromLeft(86).withHeight(30)); top.removeFromLeft(4); save.setBounds(top.removeFromLeft(86).withHeight(30)); top.removeFromLeft(10);
    eight.setBounds(top.removeFromLeft(90).withHeight(30)); masterLab.setBounds(top.removeFromLeft(60).withHeight(30)); master.setBounds(top.removeFromLeft(110).withHeight(30));
    status.setBounds(10, kTop - 6, getWidth() - 20, 14);
    int x = 10, y = kTop + 12, rowH = 0; const int W = getWidth() - 20;
    for (auto& g : groups) {
        if (x + g->w > 10 + W) { x = 10; y += rowH + 8; rowH = 0; }
        g->box.setBounds(x, y, g->w, g->h);
        int cx = x + kPad, cy = y + kHead;
        for (size_t i = 0; i < g->knobs.size(); ++i) {
            const int col = (int) i % kCols, row = (int) i / kCols;
            auto* c = g->knobs[i]; const int bx = cx + col * kCell, by = cy + row * kKnobH;
            c->label.setBounds(bx, by, kCell, 12); c->s->setBounds(bx + 2, by + 12, kCell - 4, kKnobH - 14);
        }
        cy += ((int) g->knobs.size() + kCols - 1) / kCols * kKnobH;
        for (size_t i = 0; i < g->toggles.size(); ++i) g->toggles[i]->t->setBounds(cx + ((int) i % 2) * (2 * kCell), cy + ((int) i / 2) * kToggleH, 2 * kCell, kToggleH);
        cy += ((int) g->toggles.size() + 1) / 2 * kToggleH;
        for (auto* c : g->combos) { c->label.setBounds(cx, cy, 4 * kCell, 12); c->c->setBounds(cx, cy + 14, 4 * kCell, 24); cy += kComboH; }
        x += g->w + 8; rowH = std::max(rowH, g->h);
    }
}
