#pragma once
#include <memory>
#include <string>

namespace toy { class Application; }
namespace toylua
{
std::unique_ptr<toy::Application> makePreview(std::string script);
}
