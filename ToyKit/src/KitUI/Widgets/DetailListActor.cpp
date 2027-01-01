#include "KitUI/Widgets/DetailListActor.h"
#include "KitUI/StandardUI.h"
#include "Engine/Core/Application.h"
#include "Asset/AssetManager.h"
#include "Asset/Font/TextFont.h"
#include "Asset/Material/Texture.h"
#include "Graphics/Sprite/NineSliceSpriteComponent.h"
#include "Graphics/Sprite/TextSpriteComponent.h"

namespace toy::kit {
namespace {
void Text(TextSpriteComponent* sprite, const std::string& value, float x, float y,
          float width, float height, bool right = false)
{
    sprite->SetVisible(!value.empty());
    if (value.empty())
    {
        return;
    }
    if (sprite->GetText() != value)
    {
        sprite->SetText(value);
    }
    if (auto texture = sprite->GetTexture())
    {
        const auto w = float(texture->GetWidth()), h = float(texture->GetHeight());
        const float scale = std::min({1.f, width / std::max(1.f,w), height / std::max(1.f,h)});
        sprite->SetScale(scale, scale);
        sprite->SetOffset(Vector3(x + (right ? width - w * scale : 0), y + (height - h * scale) / 2, 0));
    }
}

std::string Wrap(TextSpriteComponent* text, std::string_view source, int width)
{
    std::string output;
    auto* font = text->GetFont()->GetNativeFont();
    while (!source.empty())
    {
        auto line = source.substr(0, source.find('\n'));
        size_t length = 0;
        if (!line.empty() && (!font || !TTF_MeasureString(font, line.data(), line.size(), width, nullptr, &length) || !length))
        {
            length = line.size();
        }
        output.append(line.substr(0, length));
        source.remove_prefix(length);
        if (source.starts_with('\n'))
        {
            source.remove_prefix(1);
        }
        if (!source.empty())
        {
            output += '\n';
        }
    }
    return output;
}
}

DetailListActor::DetailListActor(Application* app, const MenuDesc& definition)
    : UIScreen(app), desc(definition)
{
    if (!desc.dynamic || !desc.ValidSource())
    {
        throw std::invalid_argument("Invalid detail list");
    }
    SetActorID("DetailList");
    auto style = StandardUI::Menu();
    SetTransition(style.transition);
    SetPausesGame(desc.pauseGame);
    frame.Create(this, 900, 901);
    frame.ApplyStyle(style.frame);
    auto* assets = app->GetAssetManager();
    auto [mount, path] = assets->SplitPath(style.defaultFontPath);
    auto font = assets->GetFont(mount, path, style.defaultFontSize);
    auto text = [&](Vector3 color) {
        auto* result = CreateComponent<TextSpriteComponent>(1000, VisualLayer::UI);
        result->SetFont(font);
        result->SetSoftShadow();
        result->SetColor(color);
        return result;
    };
    const Vector3 accent(.56f, .85f, 1.f);
    title = text(style.selectedTextColor);
    position = text(accent);
    empty = text(style.textColor);
    footer = text(accent);
    reason = text(Vector3(1.f, .78f, .47f));
    description = text(style.selectedTextColor);
    for (int i = 0; i < desc.dynamic->visibleRows; ++i)
    {
        rows.push_back({text(style.selectedTextColor), text(accent)});
    }
    cursor = CreateComponent<NineSliceSpriteComponent>(950, VisualLayer::UI);
    cursor->SetTexture(assets->GetRoundedRectTexture(6));
    cursor->SetBorder(6);
    cursor->SetColor(style.cursorColor);
    cursor->SetAlpha(.55f);
    separator = CreateComponent<NineSliceSpriteComponent>(950, VisualLayer::UI);
    separator->SetTexture(assets->GetWhite1x1Texture());
    separator->SetBorder(0);
    separator->SetColor(style.frame.lineColor);
    icon = CreateComponent<NineSliceSpriteComponent>(990, VisualLayer::UI);
    icon->SetBorder(0);
    OnHidden();
}

void DetailListActor::Present(UILayout layout, MenuContent values, MenuHandler handler)
{
    entries = std::move(values.entries);
    status = std::move(values.status);
    select = std::move(handler);
    first = selected = 0;
    feedback.clear();
    const auto& options = *desc.dynamic;
    layout.size.y = 64 + options.visibleRows * desc.itemHeight + (options.showIcon || options.showDescription ? 112 : 0);
    if (select && (!options.actionLabel.empty() || options.refreshOnSelect))
    {
        layout.size.y += 40;
    }
    if (options.showDisabledReason)
    {
        layout.size.y += 36;
    }
    SetLayout(layout);
    Show();
}

void DetailListActor::OnHidden()
{
    frame.SetVisible(false);
    for (auto* part : {cursor, separator, icon})
    {
        part->SetVisible(false);
    }
    for (auto* part : {title, position, empty, description, footer, reason})
    {
        part->SetVisible(false);
    }
    for (auto row : rows)
    {
        row.label->SetVisible(false);
        row.value->SetVisible(false);
    }
    select = {};
}

void DetailListActor::OnUIInput(const UIInput& input)
{
    if (input.Cancel())
    {
        Hide();
        return;
    }
    if (entries.empty())
    {
        return;
    }
    if (input.Vertical())
    {
        feedback.clear();
        selected = UIInput::MoveSelection(selected, input.Vertical(), int(entries.size()), true);
        first = std::clamp(first, selected - int(rows.size()) + 1, selected);
        Refresh();
    }
    if (input.Confirm() && select && entries[selected].enabled)
    {
        auto handler = select;
        const auto id = entries[selected].id;
        handler(desc.id, id);
    }
}

void DetailListActor::Reload(MenuContent values, std::string message)
{
    const std::string key = entries.empty() ? "" : entries[selected].id;
    entries = std::move(values.entries);
    status = std::move(values.status);
    feedback = std::move(message);
    const auto it = std::ranges::find(entries, key, &MenuEntry::id);
    selected = it == entries.end() ? std::min(selected, std::max(0, int(entries.size())-1)) : int(it-entries.begin());
    first = std::clamp(first, std::max(0, selected-int(rows.size())+1),
                       std::min(selected, std::max(0, int(entries.size())-int(rows.size()))));
    Refresh();
}

void DetailListActor::Refresh()
{
    const auto& options = *desc.dynamic;
    frame.SetVisible(true);
    frame.SetRect(GetLocalRect());
    const float width = GetRect().size.x, h = desc.itemHeight;
    const auto heading = options.showStatus && !status.empty() ? status :
        (entries.empty() ? "" : std::to_string(selected+1) + " / " + std::to_string(entries.size()));
    Text(title, desc.title, 22, 8, width*.52f-22, 36);
    Text(position, heading, width*.55f, 8, width*.45f-22, 36, true);
    Text(empty, entries.empty() ? (options.emptyText.empty() ? "—" : options.emptyText) : "", 22, 48, width-44, h);
    cursor->SetVisible(!entries.empty());
    cursor->SetOffset(Vector3(12, 48 + (selected-first)*h, 0));
    cursor->SetSize(Vector2(width-24, h));
    for (int i = 0; i < int(rows.size()); ++i)
    {
        auto row = rows[i];
        const int index = first + i;
        if (index >= int(entries.size()))
        {
            row.label->SetVisible(false);
            row.value->SetVisible(false);
            continue;
        }
        const auto& entry = entries[index];
        const float y = 48 + h*i;
        const float valueWidth = options.showValue ? width*.28f : 0.f;
        Text(row.label, entry.label, 26, y, width-64-valueWidth, h);
        Text(row.value, options.showValue ? entry.value : "", width-26-valueWidth, y, valueWidth, h, true);
        row.label->SetAlpha(entry.enabled ? 1.f : .5f);
        row.value->SetAlpha(entry.enabled ? 1.f : .5f);
    }
    const float y = 56 + rows.size()*h;
    separator->SetVisible(options.showIcon || options.showDescription);
    separator->SetOffset(Vector3(20, y, 0));
    separator->SetSize(Vector2(width-40, 1));
    icon->SetVisible(false);
    description->SetVisible(false);
    std::string hint = feedback;
    if (hint.empty() && select && !options.actionLabel.empty())
    {
        if (!entries.empty() && entries[selected].enabled)
        {
            hint = "A  " + options.actionLabel + "      ";
        }
        hint += "B  戻る";
    }
    const bool disabled = !entries.empty() && !entries[selected].enabled;
    Text(reason, options.showDisabledReason && disabled ? entries[selected].disabledReason : "",
         24, y + (options.showIcon || options.showDescription ? 110 : 0), width-48, 34);
    Text(footer, hint, 24, GetRect().size.y-44, width-48, 36, true);
    if (entries.empty())
    {
        return;
    }
    const auto& entry = entries[selected];
    float x = 24;
    if (options.showIcon && !entry.icon.empty())
    {
        auto* assets = GetApp()->GetAssetManager();
        auto [mount, path] = assets->SplitPath(entry.icon);
        if (auto texture = assets->GetTexture(mount, path))
        {
            icon->SetTexture(texture);
            icon->SetOffset(Vector3(x, y+16, 0));
            icon->SetSize(Vector2(88,88));
            icon->SetVisible(true);
            x += 108;
        }
    }
    if (options.showDescription)
    {
        const float available = std::max(1.f, width-x-24);
        Text(description, Wrap(description, entry.description, int(available)), x, y+10, available, 100);
    }
}
} // namespace toy::kit
