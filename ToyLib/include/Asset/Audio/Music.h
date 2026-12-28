#pragma once


#include <string>
#include <cstddef>

struct stb_vorbis;

namespace toy {

// 再生ごとに独立した Ogg の読み出し位置を持つ。
class MusicDecoder
{
public:
    MusicDecoder() = default;
    ~MusicDecoder();
    MusicDecoder(const MusicDecoder&) = delete;
    MusicDecoder& operator=(const MusicDecoder&) = delete;

    bool Open(const std::string& path);
    void Rewind();
    size_t ReadChunk(unsigned char* out, size_t chunkSize);
    long GetRate() const { return mRate; }
    int GetChannels() const { return mChannels; }

private:
    stb_vorbis* mHandle{};
    long mRate{};
    int mChannels{};
};

// キャッシュで共有する楽曲情報。再生位置とファイルハンドルは保持しない。
class Music
{
public:
    bool Load(const std::string& fileName, class AssetManager* manager);
    void Unload();

    long GetRate() const     { return mRate; }
    int  GetChannels() const { return mChannels; }

    const std::string& GetFilePath() const { return mFilePath; }

private:
    std::string mFilePath;


    long mRate{};
    int  mChannels{};
};

} // namespace toy
