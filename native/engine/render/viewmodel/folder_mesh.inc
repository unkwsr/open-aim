// Inside viewmodel.cpp's anonymous namespace, after compile_source.
// AVFX v1: immutable geometry with sampled bone-local matrices. No file IO during draw.
struct FolderMesh {
    struct Vertex { float p[3], n[3], uv[2]; };
    struct Part { unsigned first, count; };
    struct Uniforms { glm::mat4 projection, model, normal; glm::vec4 tint, clock; };
    static_assert(sizeof(Vertex)==32 && sizeof(Uniforms)==224);
    ComPtr<ID3D11Buffer> vertices, indices, constants;
    ComPtr<ID3D11VertexShader> vs;
    ComPtr<ID3D11PixelShader> ps;
    ComPtr<ID3D11InputLayout> layout;
    std::vector<Part> parts;
    std::vector<glm::mat4> samples;
    unsigned frames{};
    int bone{};
    glm::vec4 color{1};
    float delay{}, duration{}, clip{}, fade{};
    bool additive{}, loop{};
    std::string event;
    static void check(bool ok) {
        if (!ok) throw std::runtime_error("Invalid AVFX mesh or settings");
    }
    FolderMesh(ID3D11Device* gpu, const custom_skins::Skin& skin, const vm::Rig& rig, const std::string& key) {
        check(!key.empty() && key.size()<=48 && key.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_-")==key.npos);
        const auto prefix="effects/"+key;
        const auto spec=read_json(skin.asset(prefix+".json"));
        check(spec.at("version")==1);
        bone=rig.index(spec.at("bone").get<std::string>());
        if (bone<0) throw std::runtime_error("Unknown effect attachment: "+spec.at("bone").get<std::string>());
        event=spec.at("event").get<std::string>();
        check(event=="always"||event=="idle"||event=="equip"||event=="inspect"||event=="reload"||event=="fire"||event=="ads");
        duration=spec.at("duration").get<float>(); delay=spec.value("delay",0.f);
        clip=spec.at("clip").get<float>(); fade=spec.value("fade",0.f);
        loop=spec.value("loop",false); additive=spec.value("blend","add")=="add";
        check(duration>0 && duration<=600 && delay>=0 && delay<=600 && clip>=0 && clip<=600 && fade>=0 && fade<=duration);
        auto tint=spec.at("color");
        const auto override_file=skin.asset(prefix+".tint.json");
        if(std::filesystem::is_regular_file(override_file)) tint=read_json(override_file).at("color");
        for(int j=0;j<4;++j){color[j]=tint.at(j).get<float>();check(color[j]>=0 && color[j]<=(j==3?1:16));}
        auto file=skin.asset(prefix+".bin");
        auto size=std::filesystem::file_size(file);
        check(size>=24 && size<=32*1024*1024);
        std::ifstream in(file,std::ios::binary);
        unsigned h[6]{};
        check(bool(in.read(reinterpret_cast<char*>(h),sizeof(h))));
        const auto nv=h[2],ni=h[3],np=h[4];
        frames=h[5];
        check(h[0]==0x58465641 && h[1]==1 && nv && nv<=500000 && ni && ni<=1500000 && ni%3==0 &&
              np && np<=128 && frames && frames<=3601 && size==24+32ull*nv+4ull*ni+8ull*np+64ull*frames*np);
        std::vector<Vertex> v(nv); std::vector<unsigned> ix(ni);
        parts.resize(np);samples.resize(frames*np);
        auto read=[&](auto& a){check(bool(in.read(reinterpret_cast<char*>(a.data()),a.size()*sizeof(a[0]))));};
        read(v);read(ix);read(parts);read(samples);
        for(auto i:ix)check(i<nv);
        for(auto p:parts)check(p.first<ni && p.count && p.count%3==0 && p.count<=ni-p.first);
        for(const auto& x:v){
            for(float f:x.p)check(std::isfinite(f));
            for(float f:x.n)check(std::isfinite(f));
            for(float f:x.uv)check(std::isfinite(f));
        }
        for(const auto& m:samples)for(int a=0;a<4;a++)for(int b=0;b<4;b++)check(std::isfinite(m[a][b]));
        auto buffer=[&](auto& dst, UINT bytes, UINT bind, const void* data){
            D3D11_BUFFER_DESC desc{};desc.ByteWidth=bytes;desc.BindFlags=bind;
            desc.Usage=data?D3D11_USAGE_IMMUTABLE:D3D11_USAGE_DEFAULT;
            D3D11_SUBRESOURCE_DATA init{data,0,0};
            require(gpu->CreateBuffer(&desc,data?&init:nullptr,&dst),"AVFX buffer");
        };
        buffer(vertices,nv*32,D3D11_BIND_VERTEX_BUFFER,v.data());
        buffer(indices,ni*4,D3D11_BIND_INDEX_BUFFER,ix.data());
        buffer(constants,sizeof(Uniforms),D3D11_BIND_CONSTANT_BUFFER,nullptr);
        const auto source=custom_skins::shader_text(skin.asset(prefix+".hlsl"));
        const auto vsb=compile_source(source.data(),source.size(),"vs_main","vs_5_0");
        const auto psb=compile_source(source.data(),source.size(),"ps_main","ps_5_0");
        require(gpu->CreateVertexShader(vsb->GetBufferPointer(),vsb->GetBufferSize(),nullptr,&vs),"AVFX VS");
        require(gpu->CreatePixelShader(psb->GetBufferPointer(),psb->GetBufferSize(),nullptr,&ps),"AVFX PS");
        const D3D11_INPUT_ELEMENT_DESC fields[]={
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R32G32_FLOAT,0,24,D3D11_INPUT_PER_VERTEX_DATA,0}};
        require(gpu->CreateInputLayout(fields,3,vsb->GetBufferPointer(),vsb->GetBufferSize(),&layout),"AVFX layout");
    }
    // Whether draw() draws anything this frame.
    bool visible(const ViewmodelInput& input,float inspect,bool idle) const {
        const bool persistent=event=="always"||event=="idle"||event=="ads";
        if(event=="idle" && (!idle || input.ads>.01f))return false;
        if(event=="ads" && input.ads<=.01f)return false;
        const float t=clock(input,inspect);
        return t>=0 && (persistent || t<duration);
    }
    float clock(const ViewmodelInput& input,float inspect) const {
        return (event=="inspect"?inspect:event=="equip"?input.equip_seconds:event=="reload"?input.reload_seconds:
                event=="fire"?input.fire_seconds:input.seconds)-delay;
    }
    void draw(ID3D11DeviceContext* ctx,const ViewmodelInput& input,float inspect,bool idle,const glm::mat4& projection,
              const glm::mat4& world,ID3D11BlendState* blendState) const {
        const bool persistent=event=="always"||event=="idle"||event=="ads";
        if(!visible(input,inspect,idle))return;
        const float t=clock(input,inspect);
        float alpha=event=="ads"?input.ads:1.f;
        if(!persistent && fade>0)alpha*=glm::clamp(std::min(t,duration-t)/fade,0.f,1.f);
        const float phase=clip>0?(loop?std::fmod(t,clip):std::min(t,clip))/clip:0.f;
        const float frame=phase*float(frames-1);
        const unsigned lo=std::min(unsigned(frame),frames-1), hi=std::min(lo+1,frames-1);
        const UINT stride=sizeof(Vertex),off=0;
        ctx->IASetInputLayout(layout.Get());ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        ctx->IASetVertexBuffers(0,1,vertices.GetAddressOf(),&stride,&off);
        ctx->IASetIndexBuffer(indices.Get(),DXGI_FORMAT_R32_UINT,0);
        ctx->VSSetShader(vs.Get(),nullptr,0);ctx->PSSetShader(ps.Get(),nullptr,0);
        ctx->VSSetConstantBuffers(0,1,constants.GetAddressOf());ctx->PSSetConstantBuffers(0,1,constants.GetAddressOf());
        ctx->OMSetBlendState(blendState,nullptr,UINT_MAX);
        for(size_t j=0;j<parts.size();++j){
            const float u=frame-float(lo);
            const auto m=world*(samples[lo*parts.size()+j]*(1.f-u)+samples[hi*parts.size()+j]*u);
            if(std::abs(glm::determinant(glm::mat3(m)))<1.e-16f)continue;
            Uniforms cb{projection,m,glm::transpose(glm::inverse(m)),color,{t,phase,alpha,input.ads}};
            ctx->UpdateSubresource(constants.Get(),0,nullptr,&cb,0,0);
            ctx->DrawIndexed(parts[j].count,parts[j].first,0);
        }
    }
};
