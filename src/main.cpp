#include <memory>

#include "DiggerScene.h"
#include "standard-game/BeStandardGame.h"
#include "standard-game/BeStandardBaseScene.h"
#include "scenes/BeSceneManager.h"

int main() {
    BeStandardGame game({
        .Title = "digger",
        .WindowMode = BeWindowMode::Fullscreen,
    });

    auto& scenes = *game.SceneManager;
    scenes.RegisterScene("digger", std::make_unique<DiggerScene>(&game));
    scenes.GetScene<BeStandardBaseScene>("digger")->Prepare();

    scenes.RequestSceneChange("digger");
    scenes.ApplyPendingSceneChange();

    game.Run();
}
