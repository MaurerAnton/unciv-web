#pragma once

#include <string>
#include <nlohmann/json.hpp>

namespace unciv {
namespace game {

// CameraStageBaseScreen - matches original project's CameraStageBaseScreen class
class CameraStageBaseScreen {
public:
    class UnCivGame* game = nullptr;

    // libGDX: protected Skin skin = new Skin(Gdx.files.internal("skin/flat-earth-ui.json"))
    std::string skin = "skin/flat-earth-ui.json";
    
    CameraStageBaseScreen() = default;
    CameraStageBaseScreen(UnCivGame* game);
    virtual ~CameraStageBaseScreen() = default;

    // libGDX Screen interface - screens override what they need.
    virtual void create() {}
    virtual void render() {}
    virtual void resize(int width, int height) { (void)width; (void)height; }
    virtual void pause() {}
    virtual void resume() {}
    virtual void dispose() {}
    virtual void hide() {}
    virtual void show() {}
    virtual void update() {}
    
    // Original: libGDX Game.setScreen(Screen) - switches the active screen.
    void setScreen(CameraStageBaseScreen* screen);
};

} // namespace game
} // namespace unciv
