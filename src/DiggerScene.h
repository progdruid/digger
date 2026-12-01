#pragma once
#include <memory>

#include <common.hpp>

#include "standard-game/BeStandardFullScene.h"
#include "DiggerWorld.h"

class FreeCameraController;
class OrbitCameraController;
struct BeProp;

// the main scene of the demo. a block of rock that can be dug into,
// lit by a single point light, viewed through either a free-fly or an orbit camera.
//
// controls:
//   f     - toggle wireframe / solid rendering of the terrain
//   c     - switch between the free camera and the orbit camera
//   enter - (hold) dig at random positions, for testing the digging algorithm
//   r     - reset the scene
//   esc   - leave the scene
class DiggerScene : public BeStandardFullScene {
    hide
    std::unique_ptr<DiggerWorld> _world;
    glm::vec3 _worldCenter = glm::vec3(0.f);
    std::unique_ptr<FreeCameraController> _freeCameraController;
    std::unique_ptr<OrbitCameraController> _orbitCameraController;
    bool _orbitCamera = false;                         
    std::shared_ptr<BeProp> _terrainProp; // gpu mesh + material built from _world
    bool _wireframe = true;

    hide
    // sets the terrain's draw state (pipeline state) to wireframe or solid, depending on _wireframe.
    auto ApplyTerrainFill() -> void;

    expose
    explicit DiggerScene(BeStandardGame* game);
    ~DiggerScene() override;

    expose
    // called once, before the scene is first shown. for initialisation.
    auto Prepare() -> void override;
    // called every frame
    auto Tick(float deltaTime) -> void override; 

    protect
    // the base class builds a scene in four steps, each of which can also be re-run on its own (see BeStandardFullScene::Reload).
    // 1. settings: camera planes, global lighting values.
    auto DefineSettings() -> void override;
    // 2. assets: the render targets (g-buffer, depth, hdr) the passes draw into, any assets.
    auto DefineAssets() -> void override;
    // 3. scene: the world itself. builds the terrain and creates the entities
    auto DefineScene() -> void override;
    // 4. passes: the order of render passes, from shadows to the final image on screen.
    auto DefinePasses() -> void override;
};
