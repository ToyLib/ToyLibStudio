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
    static bool resuming() { return !suspended.empty(); }
    bool previewRequested = false;
    void suspend();
    const std::string& script() const { return source; }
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
    struct Tab { std::string name, text; bool saved = true; };
    std::vector<Tab> tabs;
    inline static std::vector<Tab> suspended;
    inline static size_t resumeIndex = 0;
    size_t current = 0;
    std::string filename, notice;
    bool newFile = false;
    int seek = -1;
    float split = 0.f; // 0 は自動。ドラッグ後は指定した比率を維持する。
    void select(size_t index);
    void fileMenu();
    void addTab(std::string name, std::string text);
    bool changed = false;

    bool initialized = false;
    bool saved = true;
};
}
