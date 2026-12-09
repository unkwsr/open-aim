// Upstream app/site/next/js/OkAdunfX.js valHeadshotRenderer, openVaim 1.5.0.
#include "impact_emitters.hpp"

#include <glm/geometric.hpp>
#include <glm/gtc/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>

namespace aimval {
namespace {

constexpr double ve = 1.0 / 128.0;

std::vector<float> parse_float_array(const nlohmann::json& arr)
{
    std::vector<float> out;
    if (!arr.is_array()) {
        return out;
    }
    out.reserve(arr.size());
    for (const auto& item : arr) {
        out.push_back(item.is_number() ? item.get<float>() : 0.0f);
    }
    return out;
}

std::vector<std::vector<float>> parse_keyframe_array(const nlohmann::json& arr)
{
    std::vector<std::vector<float>> out;
    if (!arr.is_array()) {
        return out;
    }
    out.reserve(arr.size());
    for (const auto& row : arr) {
        out.push_back(parse_float_array(row));
    }
    return out;
}

std::string opt_string(const nlohmann::json& j, const char* key)
{
    const auto it = j.find(key);
    if (it == j.end() || !it->is_string()) {
        return {};
    }
    return it->get<std::string>();
}

double opt_double(const nlohmann::json& j, const char* key, double fallback)
{
    const auto it = j.find(key);
    if (it == j.end() || !it->is_number()) {
        return fallback;
    }
    return it->get<double>();
}

int opt_int(const nlohmann::json& j, const char* key, int fallback)
{
    const auto it = j.find(key);
    if (it == j.end() || !it->is_number()) {
        return fallback;
    }
    return it->get<int>();
}

bool opt_bool(const nlohmann::json& j, const char* key, bool fallback)
{
    const auto it = j.find(key);
    if (it == j.end() || !it->is_boolean()) {
        return fallback;
    }
    return it->get<bool>();
}

EmitterCurve parse_curve_field(const nlohmann::json& obj, const char* key)
{
    const auto it = obj.find(key);
    if (it == obj.end() || !it->is_object()) {
        return {};
    }
    return parse_emitter_curve(*it);
}

Vec3 safe_normalize(const Vec3& v)
{
    const double len2 = glm::dot(v, v);
    if (len2 <= 0.0 || !std::isfinite(len2)) {
        return Vec3{0.0, 0.0, 0.0};
    }
    return v / std::sqrt(len2);
}

double length_sq(const Vec3& v)
{
    return glm::dot(v, v);
}

Vec3 to_world(const Vec3& F, const Vec3& R, const Vec3& U, const std::vector<float>& l)
{
    const double l0 = l.size() > 0 ? static_cast<double>(l[0]) : 0.0;
    const double l1 = l.size() > 1 ? static_cast<double>(l[1]) : 0.0;
    const double l2 = l.size() > 2 ? static_cast<double>(l[2]) : 0.0;
    return F * l0 + R * l1 + U * l2;
}

float vec_at(const std::vector<float>& v, std::size_t idx, float fallback)
{
    return idx < v.size() ? v[idx] : fallback;
}

} // namespace

EmitterCurve parse_emitter_curve(const nlohmann::json& j)
{
    EmitterCurve out;
    if (!j.is_object()) {
        return out;
    }
    out.present = true;
    if (const auto it = j.find("c"); it != j.end() && it->is_array()) {
        out.has_c = true;
        out.c = parse_float_array(*it);
    }
    if (const auto it = j.find("r"); it != j.end() && it->is_array() && it->size() >= 2) {
        out.has_r = true;
        out.r_lo = parse_float_array((*it)[0]);
        out.r_hi = parse_float_array((*it)[1]);
    }
    if (const auto it = j.find("k"); it != j.end() && it->is_array() && !it->empty()) {
        out.has_k = true;
        out.k = parse_keyframe_array(*it);
    }
    if (const auto it = j.find("kHi"); it != j.end() && it->is_array() && !it->empty()) {
        out.has_k_hi = true;
        out.k_hi = parse_keyframe_array(*it);
    }
    return out;
}

std::optional<std::vector<float>> pick(const EmitterCurve& v, double r)
{
    if (!v.present) {
        return std::nullopt;
    }
    if (v.has_c) {
        return v.c;
    }
    if (v.has_r) {
        const std::size_t n = std::min(v.r_lo.size(), v.r_hi.size());
        std::vector<float> out(n);
        for (std::size_t i = 0; i < n; ++i) {
            const double lo = static_cast<double>(v.r_lo[i]);
            const double hi = static_cast<double>(v.r_hi[i]);
            out[i] = static_cast<float>(lo + (hi - lo) * r);
        }
        return out;
    }
    return std::nullopt;
}

const std::vector<float>* curve(
    const EmitterCurve& v, double t, double r, std::vector<float>& out)
{
    if (!v.present) {
        return nullptr;
    }
    if (!v.has_k) {
        if (v.has_c) {
            return &v.c;
        }
        if (v.has_r) {
            const std::size_t n = std::min(v.r_lo.size(), v.r_hi.size());
            out.resize(n);
            for (std::size_t i = 0; i < n; ++i) {
                const double lo = static_cast<double>(v.r_lo[i]);
                const double hi = static_cast<double>(v.r_hi[i]);
                out[i] = static_cast<float>(lo + (hi - lo) * r);
            }
            return &out;
        }
        return nullptr;
    }
    if (v.k.empty()) {
        return nullptr;
    }
    const std::size_t n_idx = v.k.size() - 1;
    const double n = static_cast<double>(n_idx);
    const double x = std::min(n, std::max(0.0, t * n));
    const std::size_t a = static_cast<std::size_t>(std::floor(x));
    const std::size_t b = std::min(n_idx, a + 1);
    const double w = x - static_cast<double>(a);
    const auto& A = v.k[a];
    const auto& B = v.k[b];
    const std::size_t dim = std::min(A.size(), B.size());
    out.resize(dim);
    for (std::size_t i = 0; i < dim; ++i) {
        double y = static_cast<double>(A[i]) +
                   (static_cast<double>(B[i]) - static_cast<double>(A[i])) * w;
        if (v.has_k_hi && a < v.k_hi.size() && b < v.k_hi.size() &&
            i < v.k_hi[a].size() && i < v.k_hi[b].size()) {
            const double h = static_cast<double>(v.k_hi[a][i]) +
                             (static_cast<double>(v.k_hi[b][i]) - static_cast<double>(v.k_hi[a][i])) * w;
            y += (h - y) * r;
        }
        out[i] = static_cast<float>(y);
    }
    return &out;
}

ImpactEmitters::ImpactEmitters(const nlohmann::json& data, unsigned seed)
    : rng_(seed)
{
    if (!data.is_object()) {
        return;
    }
    if (const auto it = data.find("textures"); it != data.end() && it->is_array()) {
        const std::size_t count = std::min<std::size_t>(it->size(), NT);
        textures_.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            const auto& item = (*it)[i];
            textures_.push_back(item.is_string() ? item.get<std::string>() : std::string{});
        }
    }
    if (const auto it = data.find("scaleDist");
        it != data.end() && it->is_array() && it->size() >= 2 &&
        (*it)[0].is_array() && (*it)[0].size() >= 2 &&
        (*it)[1].is_array() && (*it)[1].size() >= 2) {
        scale_dist_[0] = {(*it)[0][0].get<double>(), (*it)[0][1].get<double>()};
        scale_dist_[1] = {(*it)[1][0].get<double>(), (*it)[1][1].get<double>()};
    }
    const double raw_size_scale = opt_double(data, "sizeScale", 1.0);
    size_scale_ = raw_size_scale != 0.0 ? raw_size_scale : 1.0;
    const double raw_speed = opt_double(data, "speed", 1.0);
    speed_ = raw_speed != 0.0 ? raw_speed : 1.0;

    if (const auto it = data.find("emitters"); it != data.end() && it->is_array()) {
        emitters_.reserve(it->size());
        for (const auto& ej : *it) {
            if (!ej.is_object()) {
                continue;
            }
            EmitterDef e;
            e.tex = opt_int(ej, "tex", 0);
            e.count = opt_int(ej, "count", 1);
            e.life = parse_curve_field(ej, "life");
            e.loc = parse_curve_field(ej, "loc");
            e.vel = parse_curve_field(ej, "vel");
            e.accel = parse_curve_field(ej, "accel");
            e.size = parse_curve_field(ej, "size");
            e.rot = parse_curve_field(ej, "rot");
            e.size_life = parse_curve_field(ej, "sizeLife");
            e.color = parse_curve_field(ej, "color");
            e.alpha = parse_curve_field(ej, "alpha");
            e.sub_index = parse_curve_field(ej, "subIndex");

            if (const auto sit = ej.find("sub");
                sit != ej.end() && sit->is_array() && sit->size() >= 2) {
                e.sub = {(*sit)[0].get<float>(), (*sit)[1].get<float>()};
            }
            if (const auto pit = ej.find("pivot");
                pit != ej.end() && pit->is_array() && pit->size() >= 2) {
                e.pivot = {(*pit)[0].get<float>(), (*pit)[1].get<float>()};
            }
            if (const auto tit = ej.find("tint");
                tit != ej.end() && tit->is_array() && tit->size() >= 3) {
                e.tint = {(*tit)[0].get<float>(), (*tit)[1].get<float>(), (*tit)[2].get<float>()};
            }

            const std::string flip_str = opt_string(ej, "flip");
            if (flip_str == "RandomFlipUOnly") {
                e.flip = FlipMode::random_u;
            } else if (flip_str == "RandomFlipUVIndependent") {
                e.flip = FlipMode::random_uv_independent;
            } else {
                e.flip = FlipMode::none;
            }

            const std::string align_str = opt_string(ej, "align");
            if (align_str == "PSA_Square") {
                e.align = AlignMode::square;
            } else if (align_str == "PSA_Velocity") {
                e.align = AlignMode::velocity;
            } else {
                e.align = AlignMode::rectangle;
            }

            const std::string interp_str = opt_string(ej, "subInterp");
            if (interp_str == "PSUVIM_Random") {
                e.sub_interp = SubInterp::random;
            } else if (interp_str == "PSUVIM_Linear_Blend") {
                e.sub_interp = SubInterp::linear_blend;
            } else {
                e.sub_interp = SubInterp::linear;
            }

            const std::string mode_str = opt_string(ej, "mode");
            if (mode_str == "add") {
                e.mode = 1.0f;
            } else if (mode_str == "dark") {
                e.mode = 2.0f;
            } else if (mode_str == "tex") {
                e.mode = 3.0f;
            } else {
                e.mode = 0.0f;
            }

            e.drag = opt_double(ej, "drag", 0.0);
            e.cam_off = opt_double(ej, "camOff", 0.0);

            if (const auto sp_it = ej.find("sphere"); sp_it != ej.end() && sp_it->is_object()) {
                EmitterSphere s;
                s.surface = opt_bool(*sp_it, "surface", false);
                s.r = opt_double(*sp_it, "r", 0.0);
                s.vel = opt_bool(*sp_it, "vel", false);
                s.vel_scale = opt_double(*sp_it, "velScale", 0.0);
                e.sphere = s;
            }

            emitters_.push_back(std::move(e));
        }
    }
}

double ImpactEmitters::rnd()
{
    return dist_(rng_);
}

BloodAnchorPose blood_anchor_pose(std::uint32_t actor, double yaw,
                                  std::span<const av::sim::HitShape> shapes)
{
    BloodAnchorPose pose;
    pose.actor = actor;
    pose.yaw = yaw;
    std::array<int, 3> count{};
    for (const auto& shape : shapes) {
        const auto zone = static_cast<std::size_t>(shape.zone);
        if (zone < pose.zone.size()) {
            pose.zone[zone] += shape.center;
            ++count[zone];
        }
    }
    for (std::size_t i = 0; i < pose.zone.size(); ++i) {
        if (count[i]) pose.zone[i] /= count[i];
    }
    return pose;
}

void ImpactEmitters::follow(std::uint64_t anchor, Vec3 from, Vec3 to, double yaw_change)
{
    if (!anchor) return;
    const auto turn = glm::angleAxis(yaw_change, Vec3{0, 1, 0});
    for (auto& p : live_) {
        if (p.anchor != anchor) continue;
        p.pos = to + turn * (p.pos - from);
        p.vel = turn * p.vel;
        p.acc = turn * p.acc;
    }
}

bool ImpactEmitters::spawn(Vec3 point, double tick, std::optional<Vec3> dir, Vec3 camera,
                           std::uint64_t anchor)
{
    spawn_anchor_ = anchor;
    if (emitters_.empty()) {
        return false;
    }
    if (dir.has_value() && std::isfinite(dir->x)) {
        F_ = *dir;
    } else {
        F_ = point - camera;
    }
    if (length_sq(F_) < 1e-9) {
        return false;
    }
    F_ = glm::normalize(F_);
    tmp_ = Vec3{0.0, 1.0, 0.0};
    R_ = glm::cross(F_, tmp_);
    if (length_sq(R_) < 1e-6) {
        R_ = Vec3{1.0, 0.0, 0.0};
    }
    R_ = glm::normalize(R_);
    U_ = glm::normalize(glm::cross(R_, F_));

    const double dCm = glm::length(camera - point) * 100.0;
    const auto& k = scale_dist_;
    const double denom = k[1][0] - k[0][0];
    const double frac = denom != 0.0 ? std::min(1.0, std::max(0.0, (dCm - k[0][0]) / denom)) : 0.0;
    const double s = k[0][1] + (k[1][1] - k[0][1]) * frac;
    const double sz = size_scale_;
    const double cm = 0.01 * s * sz;

    const std::vector<float> zero3{0.0f, 0.0f, 0.0f};
    const std::vector<float> default_size{10.0f, 10.0f, 10.0f};

    for (std::size_t ei = 0; ei < emitters_.size(); ++ei) {
        const auto& e = emitters_[ei];
        if (e.tex < 0 || e.tex >= NT) {
            continue;
        }
        for (int n = 0; n < e.count; ++n) {
            Particle p;
            if (live_.size() >= MAXP) {
                p = std::move(live_.front());
                live_.erase(live_.begin());
            } else if (!spare_.empty()) {
                p = std::move(spare_.back());
                spare_.pop_back();
            }

            const auto life_vec = pick(e.life, rnd());
            const double life = (life_vec && !life_vec->empty())
                ? static_cast<double>((*life_vec)[0])
                : 0.3;
            const auto loc_vec = pick(e.loc, rnd());
            const auto vel_vec = pick(e.vel, rnd());
            const auto acc_vec = pick(e.accel, rnd());
            const auto& loc = loc_vec ? *loc_vec : zero3;
            const auto& vel = vel_vec ? *vel_vec : zero3;
            const auto& acc = acc_vec ? *acc_vec : zero3;

            p.emitter = ei;
            p.t0 = tick;
            p.life = std::max(0.02, life);
            auto size_vec = pick(e.size, rnd());
            p.size = size_vec ? std::move(*size_vec) : default_size;
            p.r_col = rnd();
            p.r_size = rnd();
            const auto rot_vec = pick(e.rot, rnd());
            p.rot = (rot_vec && !rot_vec->empty()) ? static_cast<double>((*rot_vec)[0]) : 0.0;
            p.frame0 = static_cast<int>(
                std::floor(rnd() * static_cast<double>(e.sub[0]) * static_cast<double>(e.sub[1])));
            p.scale = s * sz;
            p.fx = ((e.flip == FlipMode::random_u || e.flip == FlipMode::random_uv_independent) &&
                    rnd() < 0.5)
                ? -1.0f
                : 1.0f;
            p.fy = (e.flip == FlipMode::random_uv_independent && rnd() < 0.5) ? -1.0f : 1.0f;

            p.pos = point + to_world(F_, R_, U_, loc) * cm;
            p.vel = to_world(F_, R_, U_, vel) * cm;
            p.acc = to_world(F_, R_, U_, acc) * cm;

            if (e.sphere) {
                const double rx = rnd();
                const double ry = rnd();
                const double rz = rnd();
                D_ = Vec3{rx * 2.0 - 1.0, ry * 2.0 - 1.0, rz * 2.0 - 1.0};
                if (length_sq(D_) < 1e-6) {
                    D_ = Vec3{0.0, 0.0, 1.0};
                }
                D_ = glm::normalize(D_);
                const double sr = e.sphere->surface ? 1.0 : rnd();
                p.pos += D_ * (sr * e.sphere->r * cm);
                if (e.sphere->vel) {
                    p.vel += D_ * (e.sphere->vel_scale * cm);
                }
            }

            p.mode = e.mode;
            p.tint = e.tint;
            p.anchor = spawn_anchor_;
            live_.push_back(std::move(p));
        }
    }
    return true;
}

void ImpactEmitters::update(double tick, const av::MapCamera& camera)
{
    vertices_.clear();
    if (live_.empty()) {
        last_tick_ = tick;
        return;
    }

    const double sp = speed_;
    const double dt = !last_tick_.has_value()
        ? 0.0
        : std::max(0.0, std::min(0.1, (tick - *last_tick_) * ve)) * sp;
    last_tick_ = tick;

    const double tan_half_vfov = camera.fov_16_9 > 0.0f
        ? std::tan(static_cast<double>(camera.fov_16_9) * std::numbers::pi / 360.0) * (9.0 / 16.0)
        : std::tan(70.0 * std::numbers::pi / 360.0);
    const double pxK = 1080.0 / (2.0 * tan_half_vfov);

    const auto fwd_arr = av::map_forward(camera.yaw, camera.pitch);
    const Vec3 cam_fwd{fwd_arr[0], fwd_arr[1], fwd_arr[2]};
    Vec3 camR = glm::cross(cam_fwd, Vec3{0.0, 1.0, 0.0});
    if (length_sq(camR) < 1e-6) {
        camR = Vec3{1.0, 0.0, 0.0};
    }
    camR = glm::normalize(camR);
    Vec3 camU = glm::normalize(glm::cross(camR, cam_fwd));
    if (camera.roll != 0.0f) {
        const double cr = std::cos(static_cast<double>(camera.roll));
        const double sr = std::sin(static_cast<double>(camera.roll));
        const Vec3 rolled_r = camR * cr - camU * sr;
        const Vec3 rolled_u = camR * sr + camU * cr;
        camR = rolled_r;
        camU = rolled_u;
    }
    const Vec3 cam_pos{
        static_cast<double>(camera.eye[0]),
        static_cast<double>(camera.eye[1]),
        static_cast<double>(camera.eye[2]),
    };

    const std::vector<float> one3{1.0f, 1.0f, 1.0f};

    for (std::size_t i = 0; i < live_.size();) {
        auto& p = live_[i];
        const auto& e = emitters_[p.emitter];
        const double age = std::max(0.0, (tick - p.t0) * ve * sp);
        const double t = age / p.life;
        if (t >= 1.0) {
            spare_.push_back(std::move(p));
            live_.erase(live_.begin() + static_cast<std::ptrdiff_t>(i));
            continue;
        }
        if (dt > 0.0 && age > 0.0) {
            if (e.drag != 0.0) {
                p.vel *= std::max(0.0, 1.0 - e.drag * dt);
            }
            p.vel += p.acc * dt;
            p.pos += p.vel * dt;
        }

        const auto* sl_ptr = curve(e.size_life, t, p.r_size, cs_);
        const auto& sl = sl_ptr ? *sl_ptr : one3;
        const double cm = 0.01 * p.scale;
        const double w = static_cast<double>(vec_at(p.size, 0, 10.0f)) *
                         static_cast<double>(vec_at(sl, 0, 1.0f)) * cm;
        const double h = (e.align == AlignMode::square
                              ? static_cast<double>(vec_at(p.size, 0, 10.0f)) *
                                    static_cast<double>(vec_at(sl, 0, 1.0f))
                              : static_cast<double>(vec_at(p.size, 1, 10.0f)) *
                                    static_cast<double>(vec_at(sl, 1, 1.0f))) *
                         cm;

        if (std::max(std::abs(w), std::abs(h)) * pxK < glm::length(cam_pos - p.pos)) {
            ++i;
            continue;
        }

        Vec3 C = p.pos;
        if (e.cam_off != 0.0) {
            const Vec3 camF = safe_normalize(cam_pos - p.pos);
            C += camF * (e.cam_off * cm);
        }

        Vec3 AX{0.0, 0.0, 0.0};
        Vec3 AY{0.0, 0.0, 0.0};
        if (e.align == AlignMode::velocity) {
            const Vec3 camF = safe_normalize(p.pos - cam_pos);
            Vec3 V = p.vel;
            if (length_sq(V) < 1e-9) {
                V = camU;
            }
            V += camF * (-glm::dot(V, camF));
            if (length_sq(V) < 1e-9) {
                V = camU;
            }
            V = safe_normalize(V);
            const Vec3 W = safe_normalize(glm::cross(V, camF));
            AX = W * w;
            AY = V * h;
        } else {
            const double a = -p.rot * std::numbers::pi * 2.0;
            const double c = std::cos(a);
            const double sn = std::sin(a);
            AX = (camR * c + camU * sn) * w;
            AY = (camR * (-sn) + camU * c) * h;
        }

        const auto* col_ptr = curve(e.color, t, p.r_col, cc_);
        const auto& col = col_ptr ? *col_ptr : one3;
        const auto* al_ptr = curve(e.alpha, t, p.r_col, ca_);
        const float al = (al_ptr && !al_ptr->empty()) ? (*al_ptr)[0] : 1.0f;

        const double frames = static_cast<double>(e.sub[0]) * static_cast<double>(e.sub[1]);
        int fa = 0;
        int fb = 0;
        double bl = 0.0;
        if (frames > 1.0) {
            if (e.sub_interp == SubInterp::random) {
                fa = p.frame0;
            } else {
                const auto* sub_ptr = curve(e.sub_index, t, 0.0, ci_);
                const double raw_f = (sub_ptr && !sub_ptr->empty())
                    ? static_cast<double>((*sub_ptr)[0])
                    : t * (frames - 1.0);
                const double f = std::min(frames - 1.0, std::max(0.0, raw_f));
                fa = static_cast<int>(std::floor(f));
                fb = std::min(static_cast<int>(frames) - 1, fa + 1);
                bl = e.sub_interp == SubInterp::linear_blend ? f - static_cast<double>(fa) : 0.0;
            }
        }

        EmitterVertex v{};
        v.c[0] = static_cast<float>(C.x);
        v.c[1] = static_cast<float>(C.y);
        v.c[2] = static_cast<float>(C.z);
        v.ax[0] = static_cast<float>(AX.x);
        v.ax[1] = static_cast<float>(AX.y);
        v.ax[2] = static_cast<float>(AX.z);
        v.ay[0] = static_cast<float>(AY.x);
        v.ay[1] = static_cast<float>(AY.y);
        v.ay[2] = static_cast<float>(AY.z);
        v.p[0] = e.pivot[0];
        v.p[1] = e.pivot[1];
        v.p[2] = p.fx;
        v.p[3] = p.fy;
        v.g[0] = e.sub[0];
        v.g[1] = e.sub[1];
        v.g[2] = static_cast<float>(fa);
        v.g[3] = static_cast<float>(fb);
        v.k[0] = vec_at(col, 0, 1.0f);
        v.k[1] = vec_at(col, 1, 1.0f);
        v.k[2] = vec_at(col, 2, 1.0f);
        v.k[3] = al;
        v.t[0] = p.tint[0];
        v.t[1] = p.tint[1];
        v.t[2] = p.tint[2];
        v.t[3] = p.mode;
        v.x[0] = static_cast<float>(bl);
        v.x[1] = static_cast<float>(e.tex);
        vertices_.push_back(v);

        ++i;
    }
}

const std::vector<EmitterVertex>& ImpactEmitters::vertices() const
{
    return vertices_;
}

const std::vector<std::string>& ImpactEmitters::textures() const
{
    return textures_;
}

std::size_t ImpactEmitters::live() const
{
    return live_.size();
}

void ImpactEmitters::clear()
{
    for (auto& p : live_) {
        spare_.push_back(std::move(p));
    }
    live_.clear();
    vertices_.clear();
}

} // namespace aimval
