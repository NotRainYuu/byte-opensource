#pragma once

namespace Menu {
    void style();
    void render();
    void update(float deltaSeconds);
    void fovCircles();
    // Drops an in-progress keybind capture (call when the menu closes).
    void cancelCapture();
}
