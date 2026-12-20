#include "Asset/Audio/Music.h"
#include "Asset/AssetManager.h"
#include "stb_vorbis.h"

namespace toy {

bool Music::Load(const std::string& fileName, AssetManager* manager)
{
    Unload();
    MusicDecoder probe;
    const auto path = manager->ResolveLogicalPath(fileName).string();
    if (!probe.Open(path))
    {
        return false;
    }
    mFilePath = path;
    mRate = probe.GetRate();
    mChannels = probe.GetChannels();
    return true;
}

void Music::Unload()
{
    mRate = 0;
    mChannels = 0;
    mFilePath.clear();
}

MusicDecoder::~MusicDecoder()
{
    if (mHandle)
    {
        stb_vorbis_close(mHandle);
    }
}

bool MusicDecoder::Open(const std::string& path)
{
    if (mHandle)
    {
        stb_vorbis_close(mHandle);
    }
    int error = 0;
    mHandle = stb_vorbis_open_filename(path.c_str(), &error, nullptr);
    if (!mHandle)
    {
        mRate = 0;
        mChannels = 0;
        return false;
    }

    stb_vorbis_info info = stb_vorbis_get_info(mHandle);

    mRate = static_cast<long>(info.sample_rate);
    mChannels = info.channels;

    return true;
}

void MusicDecoder::Rewind()
{
    if (mHandle)
    {
        stb_vorbis_seek_start(mHandle);
    }
}

size_t MusicDecoder::ReadChunk(unsigned char* out, size_t chunkSize)
{
    if (!mHandle || !out || chunkSize == 0)
    {
        return 0;
    }

    // 16bit signed PCM として読み出す
    const int bytesPerSample = static_cast<int>(sizeof(short));

    // stb_vorbis_get_samples_short_interleaved の第4引数は
    // 「short要素数」であり、バイト数ではない
    int maxShorts = static_cast<int>(chunkSize / bytesPerSample);

    if (maxShorts <= 0)
    {
        return 0;
    }

    int framesRead = stb_vorbis_get_samples_short_interleaved(
        mHandle,
        mChannels,
        reinterpret_cast<short*>(out),
        maxShorts
    );

    if (framesRead <= 0)
    {
        return 0;
    }

    // デコーダーはフレーム数を返す。チャンネル数と 1 サンプルのサイズを掛けてバイト数に直す。
    return static_cast<size_t>(framesRead)
         * static_cast<size_t>(mChannels)
         * sizeof(short);
}

} // namespace toy
