#pragma once

namespace toy
{
class Application;
}

namespace gameplay
{
void CheckCombat(toy::Application& app);
void CheckCharacters(toy::Application& app);
void CheckSkyAndWeather(toy::Application& app);
void CheckFootPlane(toy::Application& app);
void CheckSimpleShadow(toy::Application& app);
void CheckCharacterLights(toy::Application& app);
void CheckLocalLights(toy::Application& app);
void CheckProjectile(toy::Application& app);
}
