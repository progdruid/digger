#include "DiggerScene.h"

#include <cmath>
#include <random>

#include <include-glfw.h>

#include "BeCamera.h"
#include "BeDrawState.h"
#include "BeInput.h"
#include "BeMaterial.h"
#include "BeProp.h"
#include "BeShaderLibrary.h"
#include "FreeCameraController.h"
#include "OrbitCameraController.h"
#include "standard-game/BeStandardGame.h"
#include "standard-game/Components.h"
#include "scenes/BeSceneManager.h"
#include "standard-render-machine/BeStandardRenderMachine.h"

namespace {
    auto CreateTerrainProp(BeStandardRenderMachine& machine, std::shared_ptr<BeMeshData> meshData) -> std::shared_ptr<BeProp> {
        auto prop = machine.CreateProp(std::move(meshData), BeShaderLibrary::GetShader("standard-pbr"), "geometry-main");
        prop->Surfaces[0].Material->SetFloat3("BaseColor", glm::vec3(0.52f, 0.44f, 0.37f));
        prop->Surfaces[0].Material->SetFloat1("Metallic", 0.0f);
        prop->Surfaces[0].Material->SetFloat1("Roughness", 0.9f);
        return prop;
    }
}

DiggerScene::DiggerScene(BeStandardGame* game) : BeStandardFullScene(game) {}
DiggerScene::~DiggerScene() = default;

auto DiggerScene::Prepare() -> void {
    BeStandardFullScene::Prepare();
    _freeCameraController = std::make_unique<FreeCameraController>(_camera.get());
    _freeCameraController->MoveSpeed = 1.0f;

    _orbitCameraController = std::make_unique<OrbitCameraController>(_camera.get(), _worldCenter, 2.0f, 30.0f);
    _orbitCameraController->ScrollSpeed = 0.2f;
    _orbitCameraController->HeightSpeed = 1.0f;
}

auto DiggerScene::Tick(float deltaTime) -> void {
    if (_game->Input->GetKeyDown(GLFW_KEY_ESCAPE)) {
        _game->Input->SetMouseCapture(false);
        _game->Window->RequestClose();
        return;
    }

    if (_game->Input->GetKeyDown(GLFW_KEY_F)) {
        _wireframe = !_wireframe;
        ApplyTerrainFill();
    }

    if (_game->Input->GetKeyDown(GLFW_KEY_C)) {
        _orbitCamera = !_orbitCamera;
    }

    if (_game->Input->GetKeyDown(GLFW_KEY_R)) {
        Reload(ReloadMask::Scene);
    }

    static float digCooldown = 0.f;
    if (digCooldown > 0.f) digCooldown -= deltaTime;
    if (digCooldown <= 0.f && _game->Input->GetKey(GLFW_KEY_ENTER)) {
        digCooldown = 0.1f;
        static std::mt19937 random { 1337 };
        // random point inside a sphere around the origin.
        constexpr float maxRadius = 1.5f;
        std::uniform_real_distribution<float> unit(0.f, 1.f);
        const float radius = maxRadius * std::cbrt(unit(random)); // cube root for uniform density
        const float cosTheta = 2.f * unit(random) - 1.f;
        const float sinTheta = std::sqrt(1.f - cosTheta * cosTheta);
        const float phi = 2.f * glm::pi<float>() * unit(random);
        const glm::vec3 direction { sinTheta * std::cos(phi), cosTheta, sinTheta * std::sin(phi) };
        _world->Dig(_worldCenter + direction * radius);

        // rebuild the whole terrain mesh and point the render component at it.
        // drops the old prop.
        _terrainProp = CreateTerrainProp(*_machine, _world->GetMeshData());
        ApplyTerrainFill();
        for (auto [entity, render] : _registry.view<RenderComponent>().each()) {
            render.Prop = _terrainProp;
        }
    }

    if (_orbitCamera) {
        _game->Input->SetMouseCapture(false);
        _orbitCameraController->Update(deltaTime, _game->Input.get());
    }
    else {
        _freeCameraController->Update(deltaTime, _game->Input.get());
    }

    BeStandardFullScene::Tick(deltaTime);
}

auto DiggerScene::DefineSettings() -> void {
    _camera->NearPlane = 0.01f;
    _camera->FarPlane = 50.0f;
    _machine->UniformMaterial->SetFloat3("AmbientColor", glm::vec3(0.02f));
}

auto DiggerScene::DefineAssets() -> void {
    _machine->ClearTargets();
    _machine->ClearDrawStates();

    _machine->DeclareGBufferTarget("Digger_Albedo_RGB", SenFormat::R11G11B10_Float);
    _machine->DeclareGBufferTarget("Digger_WorldNormal_XYZ", SenFormat::RGBA16_Float);
    _machine->DeclareGBufferTarget("Digger_ORM_RGB", SenFormat::RGBA8_Unorm);
    _machine->DeclareGBufferTarget("Digger_Emissive_RGB", SenFormat::R11G11B10_Float);
    _machine->DeclareDepthTarget("Digger_Depth", SenFormat::Depth32);
    _machine->DeclareTextureTarget("Digger_HDR", SenFormat::R11G11B10_Float);
    _machine->DeclareTextureTarget("Digger_Tonemapper", SenFormat::R11G11B10_Float);
}

auto DiggerScene::DefineScene() -> void {
    _registry.clear();

    // a solid block of 32x24x32 cells, 4x3x4 world units in size.
    constexpr DiggerWorldSettings settings {
        .Dimensions = { 32, 24, 32 },
        .CellWorldSize = 0.125f,
    };
    _world = std::make_unique<DiggerWorld>(settings);

    // a solid block has no visible surface, so dig a starting cave at the centre.
    // the camera and the lamp are placed inside it.
    _worldCenter = glm::vec3(settings.Dimensions) * settings.CellWorldSize * 0.5f;
    const glm::vec3 center = _worldCenter;
    _world->Dig(center);

    // turn the world's triangles into a renderable prop.
    _terrainProp.reset();
    const auto meshData = _world->GetMeshData();
    _terrainProp = CreateTerrainProp(*_machine, meshData);
    ApplyTerrainFill();

    CreateEntity(_registry,
         NameComponent{ .Name = "terrain" },
         TransformComponent{},
         RenderComponent{ .Prop = _terrainProp, .CastShadows = false/*true*/ }
    );

    CreateEntity(_registry,
         NameComponent{ .Name = "lamp" },
         TransformComponent{ .Position = center },
         PointLightComponent{ .Radius = 3.0f, .Color = glm::vec3(1.0f, 0.89f, 0.72f), .Power = 2.0f, .CastsShadows = false/*true*/, }
    );

    // all lights and shadows are off currently
    
    _camera->Position = center;
}

auto DiggerScene::DefinePasses() -> void {
    _machine->ClearPasses();

    // render shadow maps for the lights
    _machine->AddShadowPass();                                            
    // draw the scene's props into the g-buffer
    _machine->AddGeometryPass();                                          
    // light the g-buffer into an hdr image
    _machine->AddLightingPass("Digger_HDR");                           
    // tonemap the hdr down
    _machine->AddTonemapperPass("Digger_HDR", "Digger_Tonemapper"); 
    // render the resulting tonemapped image to the screen (backbuffer)
    _machine->AddBackbufferPass("Digger_Tonemapper");                  

    _machine->InitialisePasses();
}

auto DiggerScene::ApplyTerrainFill() -> void {
    if (!_terrainProp) {
        return;
    }

    const auto shader = BeShaderLibrary::GetShader("standard-pbr");
    const auto fill = _wireframe ? SenFill::Wireframe : SenFill::Solid;
    _machine->SetDrawState(_terrainProp->Surfaces[0], BeDrawState::Create(*shader).SetFill(fill).Build());
}
