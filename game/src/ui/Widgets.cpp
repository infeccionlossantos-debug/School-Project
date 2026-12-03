#include "ui/Widgets.hpp"

namespace gallimon {
namespace {

Color rgba(int r, int g, int b, float a = 1) {
    return Color{r / 255.f, g / 255.f, b / 255.f, a};
}

}  // namespace

bool UiRect::contains(float px, float py) const {
    return px >= x && py >= y && px < x + w && py < y + h;
}

void UiLayer::clear() { buttons_.clear(); }

void UiLayer::add(UiButton button) { buttons_.push_back(std::move(button)); }

void UiLayer::pointer(float x, float y) {
    for (UiButton& button : buttons_) {
        button.hover = button.enabled && button.rect.contains(x, y);
    }
}

std::string UiLayer::click(float x, float y) {
    for (const UiButton& button : buttons_) {
        if (button.enabled && button.rect.contains(x, y)) return button.id;
    }
    return "";
}

void UiLayer::draw(Renderer& gfx) const {
    for (const UiButton& button : buttons_) {
        const float lift = button.hover && button.enabled ? -2.f : 0.f;
        const float x = button.rect.x;
        const float y = button.rect.y + lift;
        const float w = button.rect.w;
        const float h = button.rect.h;
        Color top = rgba(26, 26, 26);
        Color bottom = rgba(12, 12, 12);
        Color border = rgba(255, 255, 255, 0.16f);
        Color text = rgba(255, 255, 255);
        if (!button.enabled) {
            top.a = 0.45f;
            bottom.a = 0.45f;
            text = rgba(160, 160, 160);
        } else if (button.style == 0) {
            top = button.hover ? rgba(255, 68, 68) : rgba(184, 0, 0);
            bottom = button.hover ? rgba(184, 0, 0) : rgba(139, 0, 0);
            border = rgba(255, 120, 120);
            text = rgba(255, 208, 208);
        } else if (button.style == 2) {
            top = button.hover ? rgba(60, 8, 8) : rgba(8, 2, 2);
            bottom = top;
            border = button.hover ? rgba(139, 0, 0) : rgba(255, 255, 255, 0.12f);
            text = button.hover ? rgba(255, 255, 255) : rgba(153, 153, 153);
        } else if (button.style == 3) {
            top = button.hover ? rgba(37, 37, 37) : rgba(26, 26, 26);
            bottom = rgba(17, 17, 17);
            border = button.hover ? rgba(184, 0, 0) : rgba(184, 0, 0, 0.35f);
            text = rgba(255, 221, 176);
        } else if (button.hover) {
            top = rgba(40, 16, 16);
            bottom = rgba(24, 10, 10);
            border = rgba(184, 0, 0, 0.7f);
        }
        gfx.fillGradient(x, y, w, h, top, bottom, 8);
        gfx.strokeRect(x, y, w, h, border, button.style == 2 ? 1.f : 2.f, 8);
        if (button.detail.empty()) {
            gfx.drawText(button.label, x + 8, y, w - 16, h, text, button.style == 2 ? 13.f : 15.f, true, true);
        } else {
            gfx.drawText(button.label, x + 12, y + 4, w * 0.62f, h - 8, text, 14.f, false, true);
            gfx.drawText(button.detail, x + w * 0.62f, y + 4, w * 0.38f - 12, h - 8, rgba(176, 160, 128), 11.f, true, false);
        }
    }
}

}  // namespace gallimon
