#pragma once
#include <memory>

#include <common.hpp>

#include "standard-game/BeStandardFullScene.h"
#include "DiggerWorld.h"

class FreeCameraController;
class OrbitCameraController;
struct BeProp;

class DiggerScene : public BeStandardFullScene {
    hide
    std::unique_ptr<DiggerWorld> _world;
    glm::vec3 _worldCenter = glm::vec3(0.f);
    std::unique_ptr<FreeCameraController> _freeCameraController;
    std::unique_ptr<OrbitCameraController> _orbitCameraController;
    bool _orbitCamera = false;
    std::shared_ptr<BeProp> _terrainProp;
    bool _wireframe = true;

    hide
    auto ApplyTerrainFill() -> void;

    expose
    explicit DiggerScene(BeStandardGame* game);
    ~DiggerScene() override;

    expose
    auto Prepare() -> void override;
    auto Tick(float deltaTime) -> void override;

    protect
    auto DefineSettings() -> void override;
    auto DefineAssets() -> void override;
    auto DefineScene() -> void override;
    auto DefinePasses() -> void override;
};
