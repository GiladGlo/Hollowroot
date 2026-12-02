#include "Game.h"
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <utility>

namespace {
using Size = std::pair<int,int>;

GLFWmonitor* ActiveMonitor() {
    int count=0;
    GLFWmonitor** monitors=glfwGetMonitors(&count);
    return count ? monitors[std::clamp(GetCurrentMonitor(),0,count-1)] : nullptr;
}

Size WorkArea(GLFWmonitor* monitor) {
    int x,y,w,h,left,top,right,bottom;
    glfwGetMonitorWorkarea(monitor,&x,&y,&w,&h);
    glfwGetWindowFrameSize(glfwGetCurrentContext(),&left,&top,&right,&bottom);
    return {std::max(1,w-left-right),std::max(1,h-top-bottom)};
}

std::vector<Size> Sizes(GLFWmonitor* monitor, DisplayMode mode) {
    std::vector<Size> sizes;
    int count=0;
    const GLFWvidmode* modes=glfwGetVideoModes(monitor,&count);
    for(int i=0;i<count;++i) sizes.emplace_back(modes[i].width,modes[i].height);
    if(mode==DisplayMode::Windowed) {
        for(Size preset : {Size{640,360},{960,540},{1280,720},{1600,900},{1920,1080},{2560,1440}})
            sizes.push_back(preset);
        Size limit=WorkArea(monitor);
        sizes.erase(std::remove_if(sizes.begin(),sizes.end(),[&](Size s){
            return s.first>limit.first || s.second>limit.second;
        }),sizes.end());
        if(sizes.empty()) sizes.push_back(limit);
    }
    std::sort(sizes.begin(),sizes.end());
    sizes.erase(std::unique(sizes.begin(),sizes.end()),sizes.end());
    return sizes;
}
}

void Game::ApplyDisplay(DisplayMode target) {
    GLFWmonitor* monitor=ActiveMonitor();
    if(!monitor) return;
    const bool borderless=IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE);
    const bool exclusive=IsWindowFullscreen();
    if(borderless && target!=DisplayMode::Borderless) ToggleBorderlessWindowed();
    if(exclusive && target!=DisplayMode::Fullscreen) ToggleFullscreen();
    if(target==DisplayMode::Borderless) {
        if(!borderless) ToggleBorderlessWindowed();
    } else if(target==DisplayMode::Fullscreen) {
        const GLFWvidmode* desktop=glfwGetVideoMode(monitor);
        auto sizes=Sizes(monitor,target);
        Size preferred={fullWidth,fullHeight};
        if(std::find(sizes.begin(),sizes.end(),preferred)==sizes.end())
            preferred={desktop->width,desktop->height};
        // Size the window before entering exclusive mode to avoid an intermediate mode switch.
        // Keep the original monitor if resizing a window that straddles two displays.
        if(!exclusive) {
            int mx,my;
            glfwGetMonitorPos(monitor,&mx,&my);
            const Vector2 pos=GetWindowPosition();
            const int cx=(int)pos.x+preferred.first/2, cy=(int)pos.y+preferred.second/2;
            if(cx>=mx && cx<mx+desktop->width && cy>=my && cy<my+desktop->height)
                SetWindowSize(preferred.first,preferred.second);
            ToggleFullscreen();
        }
        if(GetScreenWidth()!=preferred.first || GetScreenHeight()!=preferred.second)
            SetWindowSize(preferred.first,preferred.second);
    } else {
        Size limit=WorkArea(monitor);
        windowWidth=std::clamp(windowWidth,1,limit.first);
        windowHeight=std::clamp(windowHeight,1,limit.second);
        if(GetScreenWidth()!=windowWidth || GetScreenHeight()!=windowHeight) SetWindowSize(windowWidth,windowHeight);
        int x,y,w,h,l,t,r,b;
        glfwGetMonitorWorkarea(monitor,&x,&y,&w,&h);
        glfwGetWindowFrameSize(glfwGetCurrentContext(),&l,&t,&r,&b);
        Vector2 pos=GetWindowPosition();
        SetWindowPosition(std::clamp((int)pos.x,x+l,std::max(x+l,x+w-windowWidth-r)),
                          std::clamp((int)pos.y,y+t,std::max(y+t,y+h-windowHeight-b)));
    }
    displayMode=IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE) ? DisplayMode::Borderless :
                IsWindowFullscreen() ? DisplayMode::Fullscreen : DisplayMode::Windowed;
}

void Game::ChangeDisplayMode(DisplayMode mode) {
    if(displayMode==mode) return;
    if(displayMode==DisplayMode::Windowed) {
        windowWidth=GetScreenWidth();
        windowHeight=GetScreenHeight();
    }
    ApplyDisplay(mode);
    SaveSettings();
}

void Game::StepResolution(int delta) {
    GLFWmonitor* monitor=ActiveMonitor();
    if(!monitor || displayMode==DisplayMode::Borderless) return;
    auto sizes=Sizes(monitor,displayMode);
    if(sizes.empty()) return;
    Size current={GetScreenWidth(),GetScreenHeight()};
    auto it=std::lower_bound(sizes.begin(),sizes.end(),current);
    int index=(int)(it-sizes.begin());
    if(delta<0) --index;
    else if(it!=sizes.end() && *it==current) ++index;
    Size next=sizes[std::clamp(index,0,(int)sizes.size()-1)];
    if(displayMode==DisplayMode::Windowed) {windowWidth=next.first;windowHeight=next.second;}
    else {fullWidth=next.first;fullHeight=next.second;}
    ApplyDisplay(displayMode);
    SaveSettings();
}
