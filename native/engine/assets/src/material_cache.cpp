#include "av/assets/material_cache.hpp"
#include "av/core/asset_trace.hpp"
#include "av/core/json.hpp"
#include "av/core/log.hpp"
#include "av/core/path_text.hpp"

#define NOMINMAX
#include <windows.h>
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <bit>
#include <cstring>
#include <format>
#include <fstream>
#include <set>
#include <stdexcept>

namespace av::assets::material_cache {
namespace {
using json = nlohmann::json;
namespace fs = std::filesystem;
constexpr auto max_pack = std::uint64_t{2} * 1024 * 1024 * 1024;
constexpr auto max_block = std::uint64_t{512} * 1024 * 1024;
constexpr auto max_manifest = std::uint64_t{2} * 1024 * 1024;

void check(bool valid, const char* message)
{
    if (!valid) throw std::runtime_error(message);
}

class Sha256 {
public:
    Sha256() {
        check(BCryptOpenAlgorithmProvider(&provider_, BCRYPT_SHA256_ALGORITHM, nullptr, 0) >= 0,
              "Open SHA256 provider");
        if (BCryptCreateHash(provider_, &hash_, nullptr, 0, nullptr, 0, 0) < 0) {
            BCryptCloseAlgorithmProvider(provider_, 0);
            throw std::runtime_error("Create SHA256 hash");
        }
    }
    ~Sha256() {
        if (hash_) BCryptDestroyHash(hash_);
        if (provider_) BCryptCloseAlgorithmProvider(provider_, 0);
    }
    Sha256(const Sha256&) = delete;
    Sha256& operator=(const Sha256&) = delete;
    void add(const void* ptr, std::size_t n) {
        const auto* p = static_cast<const unsigned char*>(ptr);
        while (n) {
            const auto part = static_cast<ULONG>(std::min<std::size_t>(n, 64u * 1024 * 1024));
            check(BCryptHashData(hash_, const_cast<PUCHAR>(p), part, 0) >= 0, "Hash shared material bytes");
            p += part; n -= part;
        }
    }
    std::string finish() {
        std::array<unsigned char, 32> sum{};
        check(BCryptFinishHash(hash_, sum.data(), static_cast<ULONG>(sum.size()), 0) >= 0, "Finish SHA256");
        std::string result;
        result.reserve(64);
        constexpr char hex[] = "0123456789abcdef";
        for (auto v : sum) { result.push_back(hex[v >> 4]); result.push_back(hex[v & 15]); }
        return result;
    }
private:
    BCRYPT_ALG_HANDLE provider_{};
    BCRYPT_HASH_HANDLE hash_{};
};

bool digest_ok(std::string_view s) {
    return s.size() == 64 && s.find_first_not_of("0123456789abcdef") == s.npos;
}

class Reader {
public:
    explicit Reader(const fs::path& path, std::uint64_t max) : in_(path,std::ios::binary), left_(fs::file_size(path)) {
        check(bool(in_) && left_ <= max, "Invalid cache block length");
    }
    void bytes(void* p, std::size_t n) {
        check(n<=left_, "Truncated cache block");
        if (n) {
            check(bool(in_.read(static_cast<char*>(p), static_cast<std::streamsize>(n))), "Unreadable cache block");
            hash_.add(p,n);
            left_-=n;
        }
    }
    template<class T> T value() { T out{}; bytes(&out,sizeof(out)); return out; }
    [[nodiscard]] std::uint64_t remaining() const { return left_; }
    void finish(std::string_view expected) {
        check(!left_ && hash_.finish()==expected, "Shared material block checksum mismatch");
    }
private:
    std::ifstream in_;
    std::uint64_t left_{};
    Sha256 hash_;
};

std::uint64_t level_bytes(TextureFormat fmt,unsigned w,unsigned h) {
    if (fmt==TextureFormat::rgba8) return std::uint64_t(w)*h*4;
    const auto block=(fmt==TextureFormat::bc4 || fmt==TextureFormat::bc1)?8u:16u;
    return std::uint64_t((w+3)/4)*((h+3)/4)*block;
}

Texture block(const fs::path& path, std::string_view sha, std::uint64_t& payload, std::uint64_t budget) {
    Reader reader(path,max_block);
    std::array<char,8> magic{};reader.bytes(magic.data(),magic.size());
    check(std::string_view(magic.data(),magic.size())=="AVTEX001", "Invalid shared material block magic");
    const auto format=reader.value<std::uint8_t>(),color=reader.value<std::uint8_t>();
    const auto count=reader.value<std::uint64_t>();
    check(format<=static_cast<unsigned>(TextureFormat::bc3) && color<=1 && count>=1 && count<=15, "Invalid shared material descriptor");
    Texture out;out.format=static_cast<TextureFormat>(format);out.srgb=color!=0;
    unsigned next_w{},next_h{};
    for (std::uint64_t i=0;i<count;++i) {
        const auto w=reader.value<std::uint32_t>(), h=reader.value<std::uint32_t>();
        const auto n=reader.value<std::uint64_t>();
        check(w>0 && h>0 && w<=16384 && h<=16384 && n==level_bytes(out.format,w,h) && n<=reader.remaining(), "Invalid cache mip size");
        check(i==0 || (w==next_w && h==next_h), "Invalid cache mip dimensions");
        if (i==0 && out.format==TextureFormat::bc7)
            check(w%4==0 && h%4==0 && count==std::bit_width(std::max(w,h)), "Invalid cooked BC7 mip chain");
        check(payload<=budget && n<=budget-payload,"Excessive cached material payload");
        payload+=n;
        TextureMip mip{w,h,{}};mip.bytes.resize(static_cast<std::size_t>(n));
        reader.bytes(mip.bytes.data(),mip.bytes.size());out.mips.push_back(std::move(mip));
        next_w=std::max(1u,w/2);next_h=std::max(1u,h/2);
    }
    reader.finish(sha);
    return out;
}

std::optional<Pack> cached(const fs::path& source,Usage usage,const fs::path& root) {
    const auto id=source_identity(source,usage);if(!id)return std::nullopt;
    const auto manifest=root/"manifests"/(id->id+".json");
    std::error_code ec;
    if(!fs::is_regular_file(manifest,ec))return std::nullopt;
    check(fs::file_size(manifest)<=max_manifest,"Cache manifest too large");
    const auto doc=av::read_json(manifest);
    const auto& body=doc.at("manifest");
    check(body.is_object() && body.at("id")==id->id && body.at("version")==1 &&
          doc.at("sha256")==sha256_text(body.dump()),"Invalid source-bound cache manifest");
    const auto thin=body.at("thin").get<std::string>();check(digest_ok(thin),"Invalid thin pack address");
    const auto thin_path=root/"packs"/(thin+".pack");
    check(fs::file_size(thin_path)<=id->size && sha256_file(thin_path)==thin,"Thin material pack checksum mismatch");
    auto pack=read_pack(thin_path);
    check(pack.source_key==id->checksum && pack.images.empty() && pack.scene.textures.empty(),"Wrong thin material pack");
    const auto& images=body.at("images");check(images.is_array() && images.size()<=4096,"Invalid cached image table");
    std::set<std::string,std::less<>> seen;
    std::uint64_t payload=fs::file_size(thin_path);
    pack.images.reserve(images.size());
    for(const auto& entry:images) {
        const auto name=entry.at("name").get<std::string>(),sha=entry.at("block").get<std::string>();
        check(!name.empty() && name.size()<=16384 && seen.insert(name).second && digest_ok(sha),"Invalid cached image entry");
        auto texture=block(root/"blocks"/(sha+".avtex"),sha,payload,id->size);
        pack.images.push_back({name,std::move(texture)});
    }
    pack.source_key=id->source_key;
    pack.cached_source=source;
    pack.cached_checksum=id->checksum;
    return pack;
}
}

std::optional<Identity> source_identity(const fs::path& source,Usage usage) {
    static_assert(std::endian::native==std::endian::little);
    std::error_code ec;const auto size=fs::file_size(source,ec);
    if(ec || size<=36 || size>max_pack)return std::nullopt;
    std::ifstream in(source,std::ios::binary);
    std::array<char,8> magic{};std::uint32_t version{};std::uint64_t key{},length{},checksum{};
    if(!in.read(magic.data(),8) || std::string_view(magic.data(),8)!="AIMVALPK" ||
       !in.read(reinterpret_cast<char*>(&version),4) || version!=1 ||
       !in.read(reinterpret_cast<char*>(&key),8) || !in.read(reinterpret_cast<char*>(&length),8) ||
       !in.read(reinterpret_cast<char*>(&checksum),8) || length!=size-36)return std::nullopt;
    return Identity{std::format("v1-{}-{:016x}-{:016x}-{}",usage==Usage::viewmodel?"viewmodel":"equipment",key,checksum,size),checksum,size,key};
}

std::string sha256_file(const fs::path& file) {
    std::ifstream in(file,std::ios::binary);check(bool(in),"Cannot open material cache file");
    Sha256 hash;std::array<char,128*1024> buffer{};
    while(in) { in.read(buffer.data(),buffer.size()); const auto n=in.gcount(); if(n>0)hash.add(buffer.data(),static_cast<std::size_t>(n)); }
    check(in.eof()&&!in.bad(),"Cannot hash material cache file");return hash.finish();
}

std::string sha256_text(std::string_view text) { Sha256 hash;hash.add(text.data(),text.size());return hash.finish(); }

Pack read(const fs::path& source,Usage usage) {
    const auto root=av::env_path("AIMVAL_TEXTURE_CACHE_ROOT");
    if(!root.empty()) {
        const auto start=asset_trace::now();
        try {
            if(auto pack=cached(source,usage,root)) {
                asset_trace::elapsed("pack.material-cache-hit",start,av::path_text(source.filename()));
                return std::move(*pack);
            }
        } catch(const std::exception& e) {
            av::log(LogLevel::warning,"Material cache fallback for "+av::path_text(source.filename())+": "+e.what());
        }
    }
    return read_pack(source);
}

const Texture& for_use(const Pack& pack,const PackedImage& image,bool color,bool flip,bool supported) {
    if(image.texture.format!=TextureFormat::bc7 || (color==image.texture.srgb && !flip && supported) || pack.cached_source.empty())return image.texture;
    if(!pack.cached_fallback) {
        const auto id=source_identity(pack.cached_source,Usage::viewmodel);
        check(id && id->checksum==pack.cached_checksum && id->source_key==pack.source_key,"Original material source changed while loading");
        pack.cached_fallback=std::make_shared<const Pack>(read_pack(pack.cached_source));
    }
    const auto found=std::ranges::find(pack.cached_fallback->images,image.name,&PackedImage::name);
    check(found!=pack.cached_fallback->images.end(),"Missing original material image");
    asset_trace::event("texture.material-cache-fallback",image.name);
    return found->texture;
}
}