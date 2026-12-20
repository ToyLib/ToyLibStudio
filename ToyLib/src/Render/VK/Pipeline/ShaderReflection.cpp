#include "ShaderReflection.h"
#if TOY_REFLECT_ENABLED
#include <algorithm>
#include <cstring>
#include <sstream>
#ifdef __clang__
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdocumentation"
#endif
#include "../../../../External/SPIRV-Reflect/spirv_reflect_impl.h"
#ifdef __clang__
#pragma clang diagnostic pop
#endif

namespace toy::reflection
{
static Member Copy(const SpvReflectBlockVariable& v)
{
    // SSBO 末尾の可変長配列では、要素間隔が型情報にだけ記録される場合がある。
    auto stride = v.array.stride;
    if (!stride && v.type_description)
    {
        stride = v.type_description->traits.array.stride;
    }
    Member m{v.name ? v.name : "", v.offset, v.size, stride, v.numeric.matrix.stride,
             bool(v.decoration_flags & SPV_REFLECT_DECORATION_ROW_MAJOR), {}};
    for (uint32_t i = 0; i < v.member_count; ++i)
    {
        m.children.push_back(Copy(v.members[i]));
    }
    return m;
}

bool Parse(std::span<const uint8_t> bytes, Module& result, std::string& error)
{
    result = {};
    error.clear();
    auto fail = [&](std::string reason) { error = std::move(reason); return false; };
    if (bytes.size() < 20 || bytes.size() % 4)
    {
        return fail("invalid SPIR-V length");
    }
    std::vector<uint32_t> words(bytes.size()/4);
    std::memcpy(words.data(), bytes.data(), bytes.size());
    if (words[0] != SpvMagicNumber || words[1] < 0x10000 || words[1] > 0x10600 ||
        !words[3] || words[4])
    {
        return fail("invalid SPIR-V header");
    }
    // 先頭 5 ワードはヘッダー。命令長が 0、または残りのワード数を超える入力を除く。
    for (size_t i = 5; i < words.size();)
    {
        auto length = words[i] >> 16;
        if (!length || length > words.size()-i)
        {
            return fail("invalid SPIR-V instruction");
        }
        i += length;
    }

    SpvReflectShaderModule source{};
    auto status = spvReflectCreateShaderModule(bytes.size(), words.data(), &source);
    if (status != SPV_REFLECT_RESULT_SUCCESS)
    {
        return fail("SPIRV-Reflect error " + std::to_string(status));
    }
    struct Guard
    {
        SpvReflectShaderModule* ptr;
        ~Guard() { spvReflectDestroyShaderModule(ptr); }
    } guard{&source};
    auto ep = spvReflectGetEntryPoint(&source, "main");
    if (!ep)
    {
        return fail("missing entry point main");
    }
    Module m;
    m.stage = VkShaderStageFlagBits(ep->shader_stage);
    m.local = {ep->local_size.x, ep->local_size.y, ep->local_size.z};
    for (uint32_t i = 0; i < ep->descriptor_set_count; ++i)
    {
        const auto& set = ep->descriptor_sets[i];
        for (uint32_t j = 0; j < set.binding_count; ++j)
        {
            const auto& b = *set.bindings[j];
            m.bindings.push_back({b.set, b.binding, b.count, VkDescriptorType(b.descriptor_type), Copy(b.block)});
        }
    }
    uint32_t count = 0;
    if (spvReflectEnumerateEntryPointPushConstantBlocks(&source, "main", &count, nullptr))
    {
        return fail("cannot enumerate push constants");
    }
    std::vector<SpvReflectBlockVariable*> blocks(count);
    if (count && spvReflectEnumerateEntryPointPushConstantBlocks(&source, "main", &count, blocks.data()))
    {
        return fail("cannot read push constants");
    }
    for (auto b : blocks)
    {
        m.pushes.push_back(Copy(*b));
    }
    if (m.stage == VK_SHADER_STAGE_VERTEX_BIT)
    {
        for (uint32_t i = 0; i < ep->input_variable_count; ++i)
        {
            const auto& a = *ep->input_variables[i];
            if (a.decoration_flags & SPV_REFLECT_DECORATION_BUILT_IN)
            {
                continue;
            }
            // 行列は列ごとに、配列は要素ごとに連続する location を消費する。
            uint64_t slots = std::max(1u, a.numeric.matrix.column_count);
            for (uint32_t j = 0; j < a.array.dims_count; ++j)
            {
                slots *= a.array.dims[j];
                if (!slots || slots > 4096)
                {
                    return fail("unsupported vertex array");
                }
            }
            if (a.numeric.scalar.width != 32 || !a.format)
            {
                return fail("unsupported vertex format at location " + std::to_string(a.location));
            }
            for (uint32_t j = 0; j < slots; ++j)
            {
                m.inputs.push_back({a.location+j, VkFormat(a.format)});
            }
        }
    }
    std::sort(m.inputs.begin(), m.inputs.end(), [](auto a, auto b){ return a.location < b.location; });
    result = std::move(m);
    return true;
}

std::string Dump(const Module& m)
{
    std::ostringstream out;
    out << "stage=" << m.stage << " local=" << m.local[0] << ',' << m.local[1] << ',' << m.local[2];
    auto members = [&](auto& self, const Member& parent, std::string indent) -> void {
        for (const auto& c : parent.children)
        {
            out << '\n' << indent << c.name << '@' << c.offset << '+' << c.size
                << " stride=" << c.stride << " matrix=" << c.matrixStride << " row=" << c.rowMajor;
            self(self, c, indent+"  ");
        }
    };
    for (const auto& b : m.bindings)
    {
        out << "\nset=" << b.set << " binding=" << b.binding << " type=" << b.type << " count=" << b.count;
        members(members, b.block, "  ");
    }
    for (const auto& b : m.pushes)
    {
        out << "\npush";
        members(members, b, "  ");
    }
    for (const auto& a : m.inputs)
    {
        out << "\nlocation=" << a.location << " format=" << a.format;
    }
    return out.str();
}
}
#endif
