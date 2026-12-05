#include "Game.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <utility>
#include <cstdio>

Rectangle gViewRect{};

namespace {
using Size = std::pair<int, int>;

GLFWmonitor* ActiveMonitor() {
    int count = 0;
    GLFWmonitor** monitors = glfwGetMonitors(&count);
    return count ? monitors[std::clamp(GetCurrentMonitor(), 0, count - 1)] : nullptr;
}

Size WorkArea(GLFWmonitor* monitor) {
    int x, y, w, h, left, top, right, bottom;
    glfwGetMonitorWorkarea(monitor, &x, &y, &w, &h);
    glfwGetWindowFrameSize(glfwGetCurrentContext(), &left, &top, &right, &bottom);
    return { std::max(1, w - left - right), std::max(1, h - top - bottom) };
}

std::vector<Size> Sizes(GLFWmonitor* monitor, DisplayMode mode) {
    std::vector<Size> sizes;
    if (mode != DisplayMode::Windowed) { // Fullscreen / Borderless: 16:9 game resolutions up to the desktop's
        const GLFWvidmode* desktop = glfwGetVideoMode(monitor);
        for (Size s : { Size{ 960, 540 }, { 1280, 720 }, { 1366, 768 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 }, { 3840, 2160 } })
            if (s.first <= desktop->width && s.second <= desktop->height && (mode == DisplayMode::Borderless || s.first >= 1280))
                sizes.push_back(s);
        sizes.push_back({ desktop->width, desktop->height });
        std::sort(sizes.begin(), sizes.end());
        sizes.erase(std::unique(sizes.begin(), sizes.end()), sizes.end());
        return sizes;
    }
    int count = 0;
    const GLFWvidmode* modes = glfwGetVideoModes(monitor, &count);
    for (int i = 0; i < count; ++i) sizes.emplace_back(modes[i].width, modes[i].height);
    if (mode == DisplayMode::Windowed) {
        for (Size preset : { Size{ 640, 360 }, { 960, 540 }, { 1280, 720 }, { 1600, 900 }, { 1920, 1080 }, { 2560, 1440 } })
            sizes.push_back(preset);
        Size limit = WorkArea(monitor);
        sizes.erase(std::remove_if(sizes.begin(), sizes.end(), [&](Size s) { return s.first > limit.first || s.second > limit.second; }),
                    sizes.end());
        if (sizes.empty()) sizes.push_back(limit);
    }
    std::sort(sizes.begin(), sizes.end());
    sizes.erase(std::unique(sizes.begin(), sizes.end()), sizes.end());
    return sizes;
}
}

void Game::ApplyDisplay(DisplayMode target) {
    GLFWmonitor* monitor = ActiveMonitor();
    if (!monitor) return;
    const bool borderless = IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE);
    const bool exclusive = IsWindowFullscreen();
    if (borderless && target != DisplayMode::Borderless) ToggleBorderlessWindowed();
    if (exclusive && target != DisplayMode::Fullscreen) ToggleFullscreen();
    if (target == DisplayMode::Borderless) {
        if (!borderless) ToggleBorderlessWindowed();
    } else if (target == DisplayMode::Fullscreen) {
        const GLFWvidmode* desktop = glfwGetVideoMode(monitor);
        Size preferred = {
            desktop->width, desktop->height
        }; // the monitor stays at its own resolution; a lower game resolution is rendered small and stretched
        // Size the window before entering exclusive mode to avoid an intermediate mode switch.
        // Keep the original monitor if resizing a window that straddles two displays.
        if (!exclusive) {
            int mx, my;
            glfwGetMonitorPos(monitor, &mx, &my);
            const Vector2 pos = GetWindowPosition();
            const int cx = (int)pos.x + preferred.first / 2, cy = (int)pos.y + preferred.second / 2;
            if (cx >= mx && cx < mx + desktop->width && cy >= my && cy < my + desktop->height)
                SetWindowSize(preferred.first, preferred.second);
            ToggleFullscreen();
        }
        if (GetScreenWidth() != preferred.first || GetScreenHeight() != preferred.second) SetWindowSize(preferred.first, preferred.second);
    } else {
        Size limit = WorkArea(monitor);
        windowWidth = std::clamp(windowWidth, 1, limit.first);
        windowHeight = std::clamp(windowHeight, 1, limit.second);
        if (GetScreenWidth() != windowWidth || GetScreenHeight() != windowHeight) SetWindowSize(windowWidth, windowHeight);
        int x, y, w, h, l, t, r, b;
        glfwGetMonitorWorkarea(monitor, &x, &y, &w, &h);
        glfwGetWindowFrameSize(glfwGetCurrentContext(), &l, &t, &r, &b);
        Vector2 pos = GetWindowPosition();
        SetWindowPosition(std::clamp((int)pos.x, x + l, std::max(x + l, x + w - windowWidth - r)),
                          std::clamp((int)pos.y, y + t, std::max(y + t, y + h - windowHeight - b)));
    }
    displayMode = IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE) ? DisplayMode::Borderless
                  : IsWindowFullscreen()                       ? DisplayMode::Fullscreen
                                                               : DisplayMode::Windowed;
}

void Game::ChangeDisplayMode(DisplayMode mode) {
    if (displayMode == mode) return;
    if (displayMode == DisplayMode::Windowed) {
        windowWidth = GetScreenWidth();
        windowHeight = GetScreenHeight();
    }
    ApplyDisplay(mode);
    SaveSettings();
}

bool Game::GameResolution(int& w, int& h) const {
    if (displayMode == DisplayMode::Windowed || (debugDisplay && !forceDisplay) || fullWidth <= 0 || fullHeight <= 0) return false;
    if (fullWidth >= GetScreenWidth() && fullHeight >= GetScreenHeight()) return false;
    w = std::min(fullWidth, GetScreenWidth());
    h = std::min(fullHeight, GetScreenHeight());
    return true;
}

void Game::StepResolution(int delta) {
    GLFWmonitor* monitor = ActiveMonitor();
    if (!monitor) return;
    auto sizes = Sizes(monitor, displayMode);
    if (sizes.empty()) return;
    Size current = displayMode == DisplayMode::Windowed
                       ? Size{ GetScreenWidth(), GetScreenHeight() }
                       : (fullWidth > 0 ? Size{ fullWidth, fullHeight } : Size{ GetScreenWidth(), GetScreenHeight() });
    if (displayMode != DisplayMode::Windowed && std::find(sizes.begin(), sizes.end(), current) == sizes.end()) current = sizes.back();
    auto it = std::lower_bound(sizes.begin(), sizes.end(), current);
    int index = (int)(it - sizes.begin());
    if (delta < 0)
        --index;
    else if (it != sizes.end() && *it == current)
        ++index;
    Size next = sizes[std::clamp(index, 0, (int)sizes.size() - 1)];
    if (displayMode == DisplayMode::Windowed) {
        windowWidth = next.first;
        windowHeight = next.second;
        ApplyDisplay(displayMode);
    } else {
        fullWidth = next.first;
        fullHeight = next.second;
    } // no mode switch: the renderer picks it up next frame
    SaveSettings();
}

// test: --listmodes writes every monitor's video modes (and the current one) to modes.txt
void DumpVideoModes() {
    FILE* f = std::fopen("modes.txt", "w");
    if (!f) return;
    int count = 0;
    GLFWmonitor** monitors = glfwGetMonitors(&count);
    for (int m = 0; m < count; ++m) {
        const GLFWvidmode* cur = glfwGetVideoMode(monitors[m]);
        std::fprintf(f, "monitor %d %s current %dx%d @%d\n", m, glfwGetMonitorName(monitors[m]), cur->width, cur->height, cur->refreshRate);
        int n = 0;
        const GLFWvidmode* modes = glfwGetVideoModes(monitors[m], &n);
        for (int i = 0; i < n; ++i) std::fprintf(f, "  %dx%d @%d\n", modes[i].width, modes[i].height, modes[i].refreshRate);
    }
    std::fclose(f);
}
