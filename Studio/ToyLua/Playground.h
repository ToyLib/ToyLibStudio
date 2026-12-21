#pragma once
#include "Runtime.h"
#include "../../ToyKitGear/Apps/CharacterDesigner/LuaSource.h"
struct SDL_Renderer;
struct SDL_Texture;

namespace toylua
{
class Playground
{
public:
    ~Playground();
    bool draw(SDL_Renderer* renderer);
    bool running() const { return runtime.vm != nullptr; }
    bool needsFrame() const { return running() || checkAt > 0; }

private:
    void openDocument();
    bool drawEditor();
    character_designer::LuaSource syntax;
    int document = 0;
    double checkAt = 0;
    Runtime runtime;
    SDL_Texture* texture = nullptr;
    std::string source;
    std::string previous;
    bool changed = false;
    std::string draftPath;
    bool initialized = false;
    bool saved = true;
};
}
