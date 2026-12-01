#pragma once
// Reusable views and dialogs in the system-settings style.

#include "core/titles.hpp"
#include "core/util.hpp"

#include <borealis.hpp>

#include <functional>
#include <string>
#include <vector>

namespace hut::ui {

/// A horizontal progress bar drawn with the theme's accent colour.
class ProgressBar : public brls::View
{
  public:
    ProgressBar();
    void setProgress(float value) { m_progress = value; }
    void draw(NVGcontext* vg, float x, float y, float width, float height, brls::Style style,
              brls::FrameContext* ctx) override;

  private:
    float m_progress = 0;
};

/// Icon + name + one detail line, like Data Management's software list.
class GameCell : public brls::RecyclerCell
{
  public:
    GameCell();
    void setTitle(const Title& title);
    void setContent(const std::vector<u8>& icon, const std::string& name, const std::string& detail);
    static GameCell* create() { return new GameCell(); }

  private:
    brls::Image* m_icon;
    brls::Label* m_name;
    brls::Label* m_detail;
};

/// Square icon with a placeholder when there is no image.
brls::Image* makeIcon(const std::vector<u8>& jpeg, float size);

brls::Label* makeLabel(const std::string& text, float fontSize, bool secondary = false);
brls::DetailCell* makeCell(const std::string& title, const std::string& detail, std::function<void()> onClick);

/// "Update v196608 (1.2.0)" or "No update installed".
std::string updateSummary(const Title& title);

/// Pushes a screen with an opaque background, so the fade-in covers the
/// screen below instead of drawing over it and then cutting it off.
void pushScreen(brls::AppletFrame* frame);

void showInfo(const std::string& text, std::function<void()> then = [] {});
/// Confirmation with a cancel button and one confirm button.
void confirm(const std::string& text, const std::string& confirmLabel, std::function<void()> onConfirm);
/// Several choices; the last button is always "Cancel".
void choose(const std::string& text, const std::vector<std::pair<std::string, std::function<void()>>>& choices);

} // namespace hut::ui
