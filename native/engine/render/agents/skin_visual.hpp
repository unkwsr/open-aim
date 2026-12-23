#pragma once

#include "skin_geometry.hpp"
#include "skin_material.hpp"
#include "av/assets/pack.hpp"
#include "av/core/custom_skins.hpp"
#include "av/core/file_layers.hpp"
#include "av/core/log.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <future>
#include <memory>
#include <tuple>

namespace av::agents::cosmetic {
using Microsoft::WRL::ComPtr;
struct GpuMesh {
    ComPtr<ID3D11Buffer> vertices, indices; std::size_t bytes{};
};
struct Visual {
    std::shared_ptr<GpuMesh> mesh;
    std::vector<SkinMaterial> materials;
    std::vector<unsigned> materials_by_part;
    std::size_t bytes{}; std::uint64_t used{}; bool blended{};
};

inline std::vector<std::byte> read_small(const std::filesystem::path& path, std::size_t limit)
{
    std::ifstream in(path,std::ios::binary|std::ios::ate);
    const auto size = in.tellg();
    check(in && size>0 && static_cast<std::uintmax_t>(size)<=limit);
    std::vector<std::byte> out(static_cast<std::size_t>(size));
    in.seekg(0); check(bool(in.read(reinterpret_cast<char*>(out.data()), size)));
    return out;
}
inline ComPtr<ID3D11Buffer> immutable_buffer(ID3D11Device* device, const void* data, unsigned bytes, UINT flags)
{
    D3D11_BUFFER_DESC desc{}; desc.ByteWidth=bytes; desc.BindFlags=flags; desc.Usage=D3D11_USAGE_IMMUTABLE;
    D3D11_SUBRESOURCE_DATA sub{}; sub.pSysMem=data;
    ComPtr<ID3D11Buffer> out;
    if (FAILED(device->CreateBuffer(&desc,&sub,&out))) throw std::runtime_error("3P skin buffer upload failed");
    return out;
}
inline Visual load_visual(ID3D11Device* device, const FileLayers& layers, const Skin& skin,
                          std::shared_ptr<GpuMesh> shared)
{
    const auto directory = skin.preview ? "content/equipment/skin-meshes-preview" : "content/equipment/skin-meshes";
    const auto file = layers.resolve(std::filesystem::path(directory)/skin.asset);
    if (!file) throw std::runtime_error("3P skin geometry missing");
    // Parse even if another chroma shares GPU geometry; its material ranges and used joints must match.
    const auto geom=unpack_geometry(read_small(*file, 8u<<20),skin);
    if (!shared) {
        shared=std::make_shared<GpuMesh>();
        const auto vb=static_cast<unsigned>(geom.vertices.size()*sizeof(Vertex));
        const auto ib=static_cast<unsigned>(geom.indices.size()*sizeof(std::uint16_t));
        shared->vertices=immutable_buffer(device,geom.vertices.data(),vb,D3D11_BIND_VERTEX_BUFFER);
        shared->indices=immutable_buffer(device,geom.indices.data(),ib,D3D11_BIND_INDEX_BUFFER);
        shared->bytes=std::size_t(vb)+ib;
    }
    std::optional<std::filesystem::path> source;
    if (skin.source_type=="customOverride") {
        // A standalone variant pack is a distinct source; never borrow the base on failure.
        if (const auto* c=custom_skins::find(skin.id); c && c->weapon==skin.weapon &&
            c->base_id==skin.source_stem && c->has('D') && !c->overlay.empty())
            source=c->overlay/"viewmodel"/"override.pack";
    } else if (skin.source_type=="custom") {
        if (const auto* c=custom_skins::find(skin.id); c && c->weapon==skin.weapon && c->base_id==skin.source_stem)
            source=c->asset(std::filesystem::path("viewmodel")/(skin.source_stem+".pack"));
    } else {
        source=layers.resolve(std::filesystem::path("content/viewmodels")/(skin.source_stem+".pack"));
    }
    if (!source) throw std::runtime_error("3P skin source pack missing");
    const auto pack=assets::read_skin_pack(*source);
    check(pack.source_key==skin.source_key);
    Visual out; out.mesh=std::move(shared); out.bytes=out.mesh->bytes;
    // A material is often shared by the body, chamber and both magazine ranges.
    using MaterialKey=std::tuple<std::string,std::string,std::string,std::array<float,4>,float>;
    std::map<MaterialKey,unsigned> seen;
    for (const auto& p:skin.parts) {
        check(!p.cutoff); // No authored alpha-test thresholds in this path.
        out.blended |= p.blend;
        MaterialKey key{p.albedo,p.normal,p.orm,p.color,p.normal_y};
        auto [it, fresh]=seen.emplace(key,static_cast<unsigned>(seen.size()));
        if (fresh) {
            SkinMaterialSpec spec;
            spec.albedo=p.albedo; spec.normal=p.normal; spec.orm=p.orm; spec.color=p.color; spec.normal_y=p.normal_y;
            auto mat=make_skin_material(device,pack,spec);
            out.bytes+=mat.bytes; check(out.bytes<=48u*1024u*1024u);
            out.materials.push_back(std::move(mat));
        }
        out.materials_by_part.push_back(it->second);
    }
    return out;
}

// At most one optional load on a worker; no immediate context, blocking wait or pack read in draw.
// Poll once before all actors/passes. A late result for another skin never replaces the selected one.
class Presentations {
    static constexpr std::size_t budget=96u<<20;
    FileLayers layers_;
    Catalog entries_;
    std::map<std::string,Visual,std::less<>> ready_;
    std::set<std::string,std::less<>> failed_;
    std::map<std::pair<bool,std::string>,std::weak_ptr<GpuMesh>> shared_;
    std::uint64_t frame_{}; std::size_t bytes_{};
    std::string working_; std::future<Visual> job_;
public:
    explicit Presentations(FileLayers layers):layers_(std::move(layers)) {
        if (const auto file=layers_.resolve("content/equipment/skins.json")) {
            const auto data=read_small(*file,2u<<20);
            entries_=parse_catalog(nlohmann::json::parse(data.begin(),data.end()));
        }
        // Opt-in: copying this separate catalog installs the preview. Removing it restores stock.
        try {
            if (const auto file=layers_.resolve("content/equipment/skins-preview.json")) {
                const auto data=read_small(*file,2u<<20);
                append_preview(entries_,nlohmann::json::parse(data.begin(),data.end()));
            }
        } catch (const std::exception& e) {
            av::log(LogLevel::warning,std::string("Optional 3P preview unavailable: ")+e.what());
        }
    }
    void begin_frame() {
        ++frame_;
        if (!job_.valid() || job_.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
        try {
            auto v=job_.get();
            while (!ready_.empty() && (ready_.size()>=16 || bytes_+v.bytes>budget)) {
                auto old=std::min_element(ready_.begin(),ready_.end(),[](const auto& a,const auto& b){
                    return a.second.used<b.second.used;
                });
                if (old->second.used+2>=frame_) {
                    // More unique skins visible at once than this budget allows: keep current visuals.
                    // Retry only after the visible set changes, never read this pack again every frame.
                    withheld_[working_]=frame_; working_.clear(); return;
                }
                bytes_-=old->second.bytes; ready_.erase(old);
            }
            const auto& entry=entries_.at(working_);
            shared_[{entry.preview,entry.asset}]=v.mesh; bytes_+=v.bytes; v.used=frame_;
            ready_.emplace(working_,std::move(v));
        } catch(const std::exception& e) {
            failed_.insert(working_); av::log(LogLevel::warning,"3P skin "+working_+" unavailable: "+e.what());
        }
        working_.clear();
    }
    std::pair<const Skin*,const Visual*> get(ID3D11Device* device, std::string_view id,
                                             std::string_view weapon, const Rig& rig) {
        auto it=entries_.find(id);
        if (it==entries_.end() || failed_.contains(id)) return {};
        const auto& s=it->second;
        if (!matches_equipment(s, weapon, rig.equipment_id(), rig.equipment_start(), rig.names())) return {};
        if (auto active=ready_.find(id); active!=ready_.end()) {
            active->second.used=frame_; return {&s,&active->second};
        }
        if (job_.valid() || !device || (device->GetCreationFlags() & D3D11_CREATE_DEVICE_SINGLETHREADED)) return {};
        if (auto old=withheld_.find(id);old!=withheld_.end()) {
            const bool evictable=std::any_of(ready_.begin(),ready_.end(),[&](const auto& p){return p.second.used+2<frame_;});
            if (!evictable) return {};
            withheld_.erase(old);
        }
        try {
            auto geom=shared_[{s.preview,s.asset}].lock(); working_=s.id; ComPtr<ID3D11Device> gpu=device;
            job_=std::async(std::launch::async,[gpu, layers=layers_, s, geom=std::move(geom)]() mutable {
                return load_visual(gpu.Get(),layers,s,std::move(geom));
            });
        } catch(const std::exception& e) {
            failed_.insert(s.id); working_.clear(); av::log(LogLevel::warning,"3P skin "+s.id+" unavailable: "+e.what());
        }
        return {};
    }
private:
    std::map<std::string,std::uint64_t,std::less<>> withheld_;
};
} // namespace av::agents::cosmetic
