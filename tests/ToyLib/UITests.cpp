#include "TestSupport.h"
#include "ToyLib.h"
#include "UI/UIScreen.h"
#include "UI/UIStack.h"
#include <functional>

namespace tests {
namespace {
using namespace toy;

struct Screen : UIScreen
{
    using UIScreen::UIScreen;
    std::function<void()> input, lost;
    int inputs{}, hidden{}, layouts{};
    std::string events;
    void OnShow() override { events += '+'; }
    void OnShown() override { events += 's'; }
    void OnHide() override { events += '-'; }
    void OnInput(const InputState&) override
    {
        ++inputs;
        if (input)
        {
            input();
        }
    }
    void OnFocusLost() override
    {
        if (lost)
        {
            lost();
        }
    }
    void OnHidden() override { ++hidden; events += 'h'; }
    void OnLayoutChanged(const UIRect&) override { ++layouts; }
};

void StackAndInput()
{
    CHECK(ChoiceListActor::Desc{}.defaultFontPath.empty());
    CHECK(ConfirmDialogActor::Desc{}.defaultFontPath.empty());
    CHECK(MessageBoxActor::Desc{}.defaultFontPath.empty());
    Application app;
    auto& stack = *app.GetUIStack();
    Screen pause(&app), dialog(&app);
    pause.SetPausesGame(true);
    pause.Show();
    dialog.Show();
    CHECK(stack.IsGamePaused() && dialog.HasFocus() && !pause.HasFocus());
    const auto info = stack.Inspect();
    CHECK(info.size() == 2 && info[0].focused && info[0].depth == 2);
    CHECK(info[1].pausesGame && info[1].depth == 1);
    dialog.input = [&] { dialog.Hide(); };
    CHECK(stack.ProcessInput({}));
    CHECK(dialog.inputs == 1 && pause.inputs == 0 && pause.HasFocus());
    pause.SetModal(false);
    CHECK(!stack.ProcessInput({}) && stack.IsGamePaused());
    pause.input = [&] { dialog.Show(); };
    CHECK(stack.ProcessInput({}));
    CHECK(dialog.inputs == 1 && dialog.HasFocus());
    stack.Clear();
    CHECK(stack.IsEmpty() && !dialog.HasFocus() && !stack.IsGamePaused());
    {
        Screen temporary(&app);
        temporary.Show();
    }
    CHECK(stack.IsEmpty());
}

void StackMutation()
{
    Application app;
    auto& stack = *app.GetUIStack();
    Screen base(&app), front(&app), dialog(&app);
    base.SetModal(false);
    front.SetModal(false);
    base.Show();
    front.Show();
    front.input = [&] { dialog.Show(); };
    CHECK(stack.ProcessInput({}));
    CHECK(base.inputs == 0 && dialog.inputs == 0 && dialog.HasFocus());
    dialog.DestroyActor();
    CHECK(stack.GetTop() == &front);
    front.input = {};
    CHECK(!stack.ProcessInput({}));
    CHECK(front.HasFocus() && front.inputs == 2 && base.inputs == 1);
    front.input = [&] { front.SetModal(true); };
    CHECK(stack.ProcessInput({}));
    CHECK(base.inputs == 1 && stack.HasActiveModal());
    front.lost = [&] { stack.Clear(); };
    base.Show();
    CHECK(stack.IsEmpty() && !base.HasFocus() && !front.HasFocus());
}

void Navigation()
{
    UIRepeat repeat;
    CHECK(repeat.Pulse(true, true));
    repeat.Advance(.3f);
    CHECK(!repeat.Pulse(false, true));
    repeat.Advance(.11f);
    CHECK(repeat.Pulse(false, true));
    CHECK(!repeat.Pulse(false, true));
    repeat.Advance(.1f);
    CHECK(repeat.Pulse(false, true));
    CHECK(!repeat.Pulse(false, false));
    CHECK(!repeat.Pulse(false, true));
    CHECK(UIInput::MoveSelection(0, -1, 3, true) == 2);
    CHECK(UIInput::MoveSelection(2, 1, 3, false) == 2);
    CHECK(UIInput::MoveSelection(0, 1, 0, true) == 0);
    UIRect root{Vector2(-10, 20), Vector2(100, 200)};
    const auto r = root.Inset(Vector2(5, 6), Vector2(8, 220));
    CHECK(r.size.x == 87 && r.size.y == 0);
    const auto resolved = UILayout::FromRect(r, root).Resolve(root);
    CHECK(resolved.pos.x == -5 && resolved.pos.y == 26);
}

void TransitionAndLayout()
{
    Application app;
    auto* actors = app.GetActorManager();
    auto* screen = actors->Create<Screen>();
    screen->SetTransition({.duration = 1.f});
    screen->Show();
    actors->Update(.5f, true);
    CHECK(screen->IsTransitioning());
    screen->Hide();
    actors->Update(.5f, true);
    CHECK(!screen->IsTransitioning() && screen->hidden == 1);
    CHECK(!screen->IsOpen() && !screen->IsVisible());
    screen->Show();
    actors->Update(.5f, true);
    screen->Hide();
    CHECK(screen->IsVisible() && !screen->IsOpen() && !screen->HasFocus());
    const auto closing = app.GetUIStack()->Inspect();
    CHECK(app.GetUIStack()->IsEmpty() && closing.size() == 1);
    CHECK(closing.front().state == UIScreenState::Closing && closing.front().progress == .5f);
    actors->Update(.25f, true);
    screen->Show();
    CHECK(screen->GetTransitionProgress() == .25f);
    actors->Update(.75f, true);
    CHECK(screen->GetScreenState() == UIScreenState::Visible);
    screen->SetTransition({.duration = 0.f});
    screen->Hide();
    screen->Hide();
    CHECK(screen->hidden == 2 && app.GetUIStack()->Inspect().empty());
    screen->Show();
    CHECK(screen->IsOpen() && !screen->IsTransitioning());
    CHECK(screen->events == "+-h+-+s-h+s");
    UILayout layout;
    layout.size = Vector2(100, 50);
    layout.anchor = UIAnchor::Center;
    screen->SetLayout(layout);
    CHECK(screen->layouts == 1);
    CHECK(layout.Resolve({Vector2(10,20), Vector2(300,150)}).pos.x == 110);
    CHECK(layout.Resolve({Vector2(10,20), Vector2(500,150)}).pos.x == 210);
}
} // namespace

void RunUITests()
{
    Navigation();
    StackAndInput();
    StackMutation();
    TransitionAndLayout();
}
} // namespace tests
