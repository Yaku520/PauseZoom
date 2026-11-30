// Pause Zoom: zoom with the scroll wheel and pan by dragging with the left
// mouse button while the game is paused. Windows only.

#include <Geode/Geode.hpp>
#include <Geode/loader/GameEvent.hpp>
#include <Geode/loader/SettingV3.hpp>
#include <Geode/modify/CCEGLView.hpp>
#include <Geode/modify/CCMouseDispatcher.hpp>
#include <Geode/modify/CCScheduler.hpp>
#include <algorithm>
#include <cmath>

using namespace geode::prelude;

namespace {
    constexpr float MIN_ZOOM = 0.2f;
    constexpr float MAX_ZOOM = 12.f;
    // The mouse has to move this far before a left click turns into a drag,
    // so ordinary clicks on the pause menu buttons do not nudge the view.
    constexpr float DRAG_THRESHOLD = 6.f;

    // State for one pause session.
    struct ZoomState {
        bool active = false;      // we have changed the view
        CCNode* layer = nullptr;  // the node we move and scale
        CCPoint basePos;          // where it was before we touched it
        float baseScale = 1.f;
        float rel = 1.f;          // our zoom on top of the base scale
        bool pressed = false;     // left button is held
        bool dragging = false;    // ...and has moved far enough to pan
        CCPoint pressPos;
        CCPoint lastMouse;
    };
    ZoomState g;

    bool isPaused() {
        auto scene = CCDirector::get()->getRunningScene();
        if (!scene) return false;
        return scene->getChildByType<PauseLayer>(0) != nullptr;
    }

    // The game's level layer, only while a level is paused.
    CCNode* pausedLevelLayer() {
        auto pl = PlayLayer::get();
        if (!pl || !pl->m_objectLayer) return nullptr;
        if (!isPaused()) return nullptr;
        return pl->m_objectLayer;
    }

    void begin(CCNode* layer) {
        if (g.active && g.layer == layer) return;
        g = ZoomState{};
        g.active = true;
        g.layer = layer;
        g.basePos = layer->getPosition();
        g.baseScale = layer->getScale();
    }

    // Puts the level layer back the way it was.
    void restore() {
        if (!g.active) return;
        auto pl = PlayLayer::get();
        if (pl && pl->m_objectLayer == g.layer) {
            g.layer->setPosition(g.basePos);
            g.layer->setScale(g.baseScale);
        }
        g = ZoomState{};
    }

    void zoomAtMouse(CCNode* layer, float newRel) {
        newRel = std::clamp(newRel, MIN_ZOOM, MAX_ZOOM);
        float factor = newRel / g.rel;

        // Keep the point under the mouse where it is.
        auto parent = layer->getParent();
        CCPoint mouse = geode::cocos::getMousePos();
        CCPoint p = parent ? parent->convertToNodeSpace(mouse) : mouse;
        CCPoint pos = layer->getPosition();
        layer->setPosition(ccp(p.x - (p.x - pos.x) * factor, p.y - (p.y - pos.y) * factor));
        layer->setScale(g.baseScale * newRel);
        g.rel = newRel;
    }

    bool handleScroll(float y) {
        auto layer = pausedLevelLayer();
        if (!layer || y == 0.f) return false;
        begin(layer);

        // GD reports scrolling up as a negative number.
        float dir = y < 0.f ? 1.f : -1.f;
        if (Mod::get()->getSettingValue<bool>("invert-scroll")) dir = -dir;

        float step = static_cast<float>(Mod::get()->getSettingValue<double>("zoom-step"));
        zoomAtMouse(layer, g.rel * std::pow(step, dir));
        return true;
    }

    // Runs every frame, including while paused.
    void tick() {
        if (!g.active) return;
        auto layer = pausedLevelLayer();
        if (!layer || layer != g.layer) {
            // Resumed, restarted or left the level.
            restore();
            return;
        }
        if (g.pressed) {
            CCPoint m = geode::cocos::getMousePos();
            if (!g.dragging) {
                CCPoint t = m - g.pressPos;
                if (std::sqrt(t.x * t.x + t.y * t.y) >= DRAG_THRESHOLD) {
                    g.dragging = true;
                    g.lastMouse = g.pressPos;
                }
            }
            if (g.dragging) {
                CCPoint d = m - g.lastMouse;
                g.layer->setPosition(g.layer->getPosition() + d);
                g.lastMouse = m;
            }
        }
    }
}

class $modify(ZoomMouse, CCMouseDispatcher) {
    bool dispatchScrollMSG(float y, float x) {
        if (handleScroll(y)) return true;
        return CCMouseDispatcher::dispatchScrollMSG(y, x);
    }
};

class $modify(ZoomView, CCEGLView) {
    void onGLFWMouseCallBack(GLFWwindow* window, int button, int action, int mods) {
        if (button == 0) { // left button
            if (action == 1) {
                if (auto layer = pausedLevelLayer()) {
                    begin(layer);
                    g.pressed = true;
                    g.dragging = false;
                    g.pressPos = geode::cocos::getMousePos();
                }
            }
            else if (action == 0) {
                g.pressed = false;
                g.dragging = false;
            }
        }
        CCEGLView::onGLFWMouseCallBack(window, button, action, mods);
    }
};

class $modify(ZoomScheduler, CCScheduler) {
    void update(float dt) {
        CCScheduler::update(dt);
        tick();
    }
};

$on_mod(Loaded) {
    listenForKeybindSettingPresses("reset-zoom", [](Keybind const&, bool down, bool repeat, double) {
        if (!down || repeat || !g.active) return;
        auto layer = pausedLevelLayer();
        if (!layer || layer != g.layer) return;
        layer->setPosition(g.basePos);
        layer->setScale(g.baseScale);
        g.rel = 1.f;
    });
}
