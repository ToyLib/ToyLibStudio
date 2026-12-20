#pragma once

#include <any>
#include <functional>
#include <utility>
#include <string_view>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>

struct lua_State;

namespace toy::kit {

class LuaBehavior;

// Lua から呼び出されたゲーム側の API に、現在の通知に属する応答データを提供する。
class LuaContext
{
public:
    // Notify ごとに独立したゲームの応答。エラー時は要求ごと破棄される。
    template<class T> T& Response()
    {
        auto& data = EventData();
        if (!data.has_value())
        {
            return data.emplace<T>();
        }
        return std::any_cast<T&>(data);
    }
    LuaContext(const LuaContext&) = delete;

private:
    friend class LuaAPIRegistry;
    explicit LuaContext(LuaBehavior& owner) : mOwner(owner) {}
    std::any& EventData();
    LuaBehavior& mOwner;
};

// 定義は登録後に Behavior が所有する。Lua に渡すのは明示的に登録した操作だけ。
class LuaAPIRegistry
{
public:
    enum class Kind { Function, Event, Property, Enum, Parameter, Action };
    enum class Scope { Common, NPC, Player, Notify, Game };
    enum class Callback { Game, Notify };
    struct Info
    {
        Kind kind;
        Scope scope;
        std::string name, signature, description, event, example;
        bool AvailableIn(Scope environment) const
        {
            return scope == environment || (scope == Scope::Common &&
                (environment == Scope::NPC || environment == Scope::Player));
        }
    };
    // 起動時にメタデータだけを共有する。実行用ハンドラや個体は共有しない。
    void Publish(std::string game) const;
    static const std::vector<Info>& Published(std::string_view game);
    const auto& Entries() const { return mEntries; }

    // 引数名と C++ の型から Lua 用のシグネチャを組み立てる。
    template<class F>
    void Add(std::string name, std::vector<std::string> args, std::string description,
             std::string event, std::string example, F function, Callback callback = Callback::Game)
    {
        Bind({Kind::Function, CallbackScope(callback), std::move(name), {}, std::move(description),
              std::move(event), std::move(example)}, args, std::function(std::move(function)));
    }

    // Event は仕様の登録。実際の発火はホストが Notify などで行う。
    void Event(std::string name, std::string signature, std::string description, std::string example,
               Callback callback = Callback::Game);
    void Action(std::string name, std::string description);
    void Parameter(std::string name, float initial);

private:
    static Scope CallbackScope(Callback callback)
    {
        return callback == Callback::Notify ? Scope::Notify : Scope::Game;
    }
    friend class LuaBehavior;
    using Value = std::variant<std::monostate, bool, int, float, std::string>;
    using Handler = std::function<Value(LuaContext&, const std::vector<Value>&)>;
    using Native = int (*)(lua_State*);
    struct Binding
    {
        size_t index;
        Native native;
        std::vector<size_t> types;
        Handler handler;
    };
    std::vector<Info> mEntries;
    std::vector<Binding> mBindings;
    size_t Insert(Info info);
    void Standard(Info info, Native native = nullptr);
    void Install(lua_State* state, LuaBehavior& owner) const;
    static int Dispatch(lua_State* state);

    template<class T> static constexpr size_t Type()
    {
        if constexpr (std::is_void_v<T>)
        {
            return 0;
        }
        else if constexpr (std::is_same_v<T, bool>)
        {
            return 1;
        }
        else if constexpr (std::is_same_v<T, int>)
        {
            return 2;
        }
        else if constexpr (std::is_same_v<T, float>)
        {
            return 3;
        }
        else
        {
            static_assert(std::is_same_v<T, std::string>, "Unsupported Lua API type");
            return 4;
        }
    }

    template<class R, class... A>
    void Bind(Info info, const std::vector<std::string>& args, std::function<R(A...)> fn)
    {
        if (!fn)
        {
            throw std::invalid_argument("Empty Lua API handler");
        }
        BindContext(std::move(info), args, std::function<R(LuaContext&, A...)>(
            [fn = std::move(fn)](LuaContext&, A... a) { return fn(a...); }));
    }

    template<class R, class... A>
    void Bind(Info info, const std::vector<std::string>& args, std::function<R(LuaContext&, A...)> fn)
    {
        BindContext(std::move(info), args, std::move(fn));
    }

    template<class R, class... A>
    void BindContext(Info info, const std::vector<std::string>& args, std::function<R(LuaContext&, A...)> fn)
    {
        if (!fn || args.size() != sizeof...(A))
        {
            throw std::invalid_argument("Invalid Lua API arguments");
        }
        constexpr const char* names[] = {"void", "boolean", "integer", "number", "string"};
        std::vector<size_t> types{Type<std::remove_cvref_t<A>>()...};
        info.signature = "self.game:" + info.name + "(";
        for (size_t i = 0; i < args.size(); ++i)
        {
            info.signature += (i ? ", " : "") + args[i] + ": " + names[types[i]];
        }
        info.signature += std::string(") -> ") + names[Type<R>()];
        auto call = [fn = std::move(fn)](LuaContext& context, const std::vector<Value>& values) -> Value {
            return [&]<size_t... I>(std::index_sequence<I...>) -> Value {
                if constexpr (std::is_void_v<R>)
                {
                    fn(context, std::get<std::remove_cvref_t<A>>(values[I])...);
                    return {};
                }
                else
                {
                    return fn(context, std::get<std::remove_cvref_t<A>>(values[I])...);
                }
            }(std::index_sequence_for<A...>{});
        };
        mBindings.push_back({Insert(std::move(info)), nullptr, std::move(types), std::move(call)});
    }
};

} // namespace toy::kit
