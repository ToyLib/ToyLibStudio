#pragma once

#include "Render/GpuProfile.h"
#include "glad/glad.h"

namespace toy
{
// タイムスタンプを優先し、利用できない環境では経過時間クエリの対応状況を調べる。
class GLGpuProfiler final : public GpuProfiler
{
public:
    GLGpuProfiler()
    {
        if (!glad_glGetQueryiv || !glad_glGetQueryObjectiv || !glad_glGenQueries ||
            !glad_glDeleteQueries || !glad_glGetQueryObjectuiv)
        {
            return;
        }
        if (glad_glQueryCounter && glad_glGetQueryObjectui64v)
        {
            glGetQueryiv(GL_TIMESTAMP, GL_QUERY_COUNTER_BITS, &mBits);
        }
        if (mBits > 0)
        {
            Configure(GpuProfileMode::Passes);
            return;
        }
        if (!glad_glBeginQuery || !glad_glEndQuery)
        {
            return;
        }
        glGetQueryiv(GL_TIME_ELAPSED, GL_QUERY_COUNTER_BITS, &mBits);
        if (mBits > 0 && (mBits <= 32 || glad_glGetQueryObjectui64v))
        {
            Configure(GpuProfileMode::Frame);
        }
    }

    ~GLGpuProfiler() override
    {
        for (auto& slot : mSlots)
        {
            if (slot.ids[0])
            {
                glDeleteQueries(QueryCapacity(), slot.ids.data());
            }
        }
    }

    void Begin()
    {
        Advance();
        if (Profile().mode == GpuProfileMode::Off)
        {
            return;
        }
        mCurrent = nullptr;
        for (auto& slot : mSlots)
        {
            if (slot.pending)
            {
                Collect(slot);
            }
            if (!slot.pending && !mCurrent)
            {
                mCurrent = &slot;
            }
        }
        if (!mCurrent)
        {
            return Miss();
        }
        if (Elapsed())
        {
            GLint active = 0;
            glGetQueryiv(GL_TIME_ELAPSED, GL_CURRENT_QUERY, &active);
            if (active)
            {
                return Miss();
            }
        }
        if (!mCurrent->ids[0])
        {
            glGenQueries(QueryCapacity(), mCurrent->ids.data());
            if (!mCurrent->ids[0])
            {
                return Miss();
            }
        }
        Start(mCurrent->sample);
        mCurrent->pending = true;
    }

private:
    struct Slot
    {
        std::array<GLuint, GpuSample::MaxQueries> ids{};
        GpuSample sample{};
        bool pending{};
    };
    bool Elapsed() const { return Profile().capability == GpuProfileMode::Frame; }
    GLsizei QueryCapacity() const { return Elapsed() ? 1 : GpuSample::MaxQueries; }

    void Stamp(unsigned query) override
    {
        if (!Elapsed())
        {
            glQueryCounter(mCurrent->ids[query], GL_TIMESTAMP);
        }
        else if (!query)
        {
            glBeginQuery(GL_TIME_ELAPSED, mCurrent->ids[0]);
        }
        else
        {
            glEndQuery(GL_TIME_ELAPSED);
        }
    }

    void Collect(Slot& slot)
    {
        const unsigned count = Elapsed() ? 1 : slot.sample.QueryCount();
        GLint ready = 0;
        glGetQueryObjectiv(slot.ids[count - 1], GL_QUERY_RESULT_AVAILABLE, &ready);
        if (!ready)
        {
            return;
        }
        slot.pending = false;
        if (slot.sample.session != Profile().session)
        {
            return;
        }

        Ticks ticks{};
        for (unsigned i = 0; i < count; ++i)
        {
            const unsigned dest = Elapsed() ? 1 : i;
            if (mBits <= 32)
            {
                GLuint value{};
                glGetQueryObjectuiv(slot.ids[i], GL_QUERY_RESULT, &value);
                ticks[dest] = value;
            }
            else
            {
                GLuint64 value{};
                glGetQueryObjectui64v(slot.ids[i], GL_QUERY_RESULT, &value);
                ticks[dest] = value;
            }
        }
        Publish(slot.sample, ticks, mBits, 1);
    }

    GLint mBits{};
    std::array<Slot, 4> mSlots{};
    Slot* mCurrent{};
};
}
