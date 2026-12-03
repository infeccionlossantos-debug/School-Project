#pragma once

#include "gfx/Renderer.hpp"

#include <string>
#include <vector>

namespace gallimon {

struct UiRect {
    float x = 0;
    float y = 0;
    float w = 0;
    float h = 0;
    bool contains(float px, float py) const;
};

struct UiButton {
    std::string id;
    std::string label;
    std::string detail;
    UiRect rect;
    bool enabled = true;
    bool hover = false;
    // 0 atacar, 1 ítems, 2 rendirse, 3 habilidad, 4 volver, 5 menú
    int style = 0;
};

// Botones, hover y escalado. El combate no pasa por aquí.
class UiLayer {
public:
    void clear();
    void add(UiButton button);
    void pointer(float x, float y);
    std::string click(float x, float y);
    const std::vector<UiButton>& buttons() const { return buttons_; }
    void draw(Renderer& gfx) const;

private:
    std::vector<UiButton> buttons_;
};

}
