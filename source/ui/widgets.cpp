#include "ui/widgets.hpp"

#include "core/records.hpp"

namespace hut::ui {

ProgressBar::ProgressBar()
{
    this->setHeight(12);
    this->setFocusable(false);
}

void ProgressBar::draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style style,
                       brls::FrameContext* ctx)
{
    brls::Theme theme = brls::Application::getTheme();
    float radius      = height / 2;
    nvgBeginPath(vg);
    nvgRoundedRect(vg, x, y, width, height, radius);
    nvgFillColor(vg, theme["brls/slider/line_empty"]);
    nvgFill(vg);

    float filled = std::max(0.0f, std::min(1.0f, m_progress)) * width;
    if (filled > 0) {
        nvgBeginPath(vg);
        nvgRoundedRect(vg, x, y, std::max(filled, height), height, radius);
        nvgFillColor(vg, theme["brls/slider/line_filled"]);
        nvgFill(vg);
    }
}

brls::Image* makeIcon(const std::vector<u8>& jpeg, float size)
{
    auto* image = new brls::Image();
    image->setWidth(size);
    image->setHeight(size);
    image->setScalingType(brls::ImageScalingType::FIT);
    image->setCornerRadius(4);
    if (!jpeg.empty())
        image->setImageFromMem(jpeg.data(), (int)jpeg.size());
    else
        image->setBackgroundColor(brls::Application::getTheme()["brls/header/border"]);
    return image;
}

brls::Label* makeLabel(const std::string& text, float fontSize, bool secondary)
{
    auto* label = new brls::Label();
    label->setText(text);
    label->setFontSize(fontSize);
    if (secondary)
        label->setTextColor(brls::Application::getTheme()["brls/header/subtitle"]);
    return label;
}

brls::DetailCell* makeCell(const std::string& title, const std::string& detail, std::function<void()> onClick)
{
    auto* cell = new brls::DetailCell();
    cell->setText(title);
    cell->setDetailText(detail);
    cell->registerClickAction([onClick](brls::View*) {
        onClick();
        return true;
    });
    return cell;
}

GameCell::GameCell()
{
    this->setAxis(brls::Axis::ROW);
    this->setAlignItems(brls::AlignItems::CENTER);
    this->setFocusable(true);
    this->setPadding(12, 20, 12, 20);
    this->setHeight(96);

    m_icon = new brls::Image();
    m_icon->setWidth(72);
    m_icon->setHeight(72);
    m_icon->setScalingType(brls::ImageScalingType::FIT);
    m_icon->setMarginRight(24);
    this->addView(m_icon);

    auto* text = new brls::Box(brls::Axis::COLUMN);
    text->setGrow(1);
    text->setJustifyContent(brls::JustifyContent::CENTER);
    m_name = makeLabel("", 22);
    m_name->setSingleLine(true);
    m_detail = makeLabel("", 17, true);
    m_detail->setMarginTop(6);
    m_detail->setSingleLine(true);
    text->addView(m_name);
    text->addView(m_detail);
    this->addView(text);
}

void GameCell::setTitle(const Title& title)
{
    setContent(title.icon, title.name, updateSummary(title));
}

void GameCell::setContent(const std::vector<u8>& icon, const std::string& name, const std::string& detail)
{
    m_name->setText(name);
    m_detail->setText(detail);
    if (!icon.empty())
        m_icon->setImageFromMem(icon.data(), (int)icon.size());
    else
        m_icon->clear();
}

std::string updateSummary(const Title& title)
{
    if (!title.hasPatch)
        return title.hasBase ? "No update installed" : "Not installed";
    std::string text = "Update " + versionLabel(title.patchVersion);
    if (!title.displayVersion.empty())
        text += " (" + title.displayVersion + ")";
    return text + "  ·  " + storageName(title.patchStorage);
}

void pushScreen(brls::AppletFrame* frame)
{
    // Screens have no background of their own (borealis clears the window
    // once); without one the old screen shows through the whole fade.
    frame->setBackgroundColor(brls::Application::getTheme()["brls/clear"]);
    brls::Application::pushActivity(new brls::Activity(frame));
}

void showInfo(const std::string& text, std::function<void()> then)
{
    auto* dialog = new brls::Dialog(text);
    dialog->addButton("OK", [then] { then(); });
    dialog->open();
}

void confirm(const std::string& text, const std::string& confirmLabel, std::function<void()> onConfirm)
{
    auto* dialog = new brls::Dialog(text);
    dialog->addButton("Cancel", [] {});
    dialog->addButton(confirmLabel, [onConfirm] { onConfirm(); });
    dialog->open();
}

void choose(const std::string& text, const std::vector<std::pair<std::string, std::function<void()>>>& choices)
{
    auto* dialog = new brls::Dialog(text);
    for (const auto& choice : choices) {
        auto action = choice.second;
        dialog->addButton(choice.first, [action] { action(); });
    }
    dialog->addButton("Cancel", [] {});
    dialog->open();
}

} // namespace hut::ui
