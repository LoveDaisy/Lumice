#include "core/backend/gpu_scene_pack.hpp"

#include <algorithm>
#include <cassert>
#include <limits>
#include <stdexcept>

#include "config/component_table.hpp"
#include "config/raypath_color_config.hpp"
#include "core/filter_spec.hpp"
#include "core/trace_ops.hpp"

namespace lumice {
GpuFilterColorPack BuildGpuFilterColorPack(const SceneConfig* scene, const RaypathColorConfig* color, Logger& logger) {
  GpuFilterColorPack pack{};
  if (!scene || scene->ms_.empty()) {
    return pack;
  }
  const size_t n_layers = scene->ms_.size();
  size_t max_ci = 0;
  for (const auto& ms : scene->ms_) {
    max_ci = std::max(max_ci, ms.setting_.size());
  }
  if (!max_ci) {
    return pack;
  }
  pack.max_ci = max_ci;
  const size_t n_slot = n_layers * max_ci;
  const RaypathColorConfig empty_color;
  const auto& color_cfg = color ? *color : empty_color;
  pack.gates = BuildColorGateTable(color_cfg, *scene);
  pack.classes = color_cfg.compiled_ ? *color_cfg.compiled_ : BuildColorClassTable(color_cfg, *scene, pack.gates);
  pack.class_count = std::min(pack.classes.classes_.size(), kGpuMaxColorClasses);
  pack.degrade.color_class_overflow = pack.classes.classes_.size() - pack.class_count;
  if (pack.degrade.color_class_overflow) {
    ILOG_ERROR(logger, "GPU scene packing: dropping {} classes above device limit {}",
               pack.degrade.color_class_overflow, kGpuMaxColorClasses);
  }
  RandomNumberGenerator proto_rng(0xC0FEFEEDu);
  std::vector<DeviceFilterDesc> descs(n_slot);
  std::vector<DeviceFilterDesc> all_sub_descs;
  std::vector<uint8_t> and_term_counts_flat;

  for (size_t mi = 0; mi < n_layers; ++mi) {
    const auto& ms = scene->ms_[mi];
    for (size_t ci = 0; ci < ms.setting_.size(); ++ci) {
      const auto& setting = ms.setting_[ci];
      Crystal proto = MakeCrystal(proto_rng, setting.crystal_.param_);
      size_t slot = mi * max_ci + ci;
      descs[slot] = detail::BuildDeviceFilterDesc(setting.filter_, proto, setting.crystal_.axis_);
      if (descs[slot].type == kDeviceFilterTypeComplex) {
        const auto* complex_p = std::get_if<ComplexFilterParam>(&setting.filter_.param_);
        assert(complex_p != nullptr && "Complex desc type without ComplexFilterParam variant");
        descs[slot].sub_desc_start = static_cast<uint32_t>(all_sub_descs.size());
        descs[slot].and_terms_start = static_cast<uint32_t>(and_term_counts_flat.size());
        detail::BuildComplexSubDescs(*complex_p, proto, descs[slot], all_sub_descs, and_term_counts_flat);
      }
    }
  }

  const size_t color_desc_region = n_slot * kGpuColorMaxGroupsPerSlot;
  std::vector<DeviceFilterDesc> color_descs(color_desc_region);
  std::vector<uint8_t> color_bit_map(color_desc_region * kDeviceFilterMaxOrClauses, ComponentTable::kNoBit);
  bool any_color_group = false;
  auto& color_logger = logger;
  for (size_t mi = 0; mi < n_layers; ++mi) {
    const auto& ms = scene->ms_[mi];
    for (size_t ci = 0; ci < ms.setting_.size(); ++ci) {
      const auto& setting = ms.setting_[ci];
      ColorGatePlacement placement =
          ColorGatePlacementFor(pack.gates, static_cast<IdType>(mi), setting.crystal_.id_, setting.population_);
      if (placement.predicates_.empty()) {
        continue;
      }
      RandomNumberGenerator color_proto_rng(0xC0FEFEEDu ^ static_cast<uint32_t>(mi * 65537u + ci));
      Crystal proto = MakeCrystal(color_proto_rng, setting.crystal_.param_);
      ColorPlacementGrouping grouping = GroupPlacementBySymmetry(placement);
      const std::vector<uint8_t>& group_symmetry = grouping.group_symmetry_;
      const std::vector<size_t>& group_of = grouping.group_of_;
      const size_t group_count_raw = group_symmetry.size();
      if (group_count_raw > kGpuColorMaxGroupsPerSlot) {
        ILOG_ERROR(color_logger,
                   "GPU scene packing: color placement (layer={}, crystal_id={}) produced {} "
                   "symmetry groups, exceeding kGpuColorMaxGroupsPerSlot={} — dropping the excess {} group(s) rather "
                   "than overflowing color_descs / color_bit_map. Raise kGpuColorMaxGroupsPerSlot (+ Metal sibling) "
                   "if this config is intentional.",
                   mi, setting.crystal_.id_, group_count_raw, kGpuColorMaxGroupsPerSlot,
                   group_count_raw - kGpuColorMaxGroupsPerSlot);
        pack.degrade.symmetry_group_overflow += group_count_raw - kGpuColorMaxGroupsPerSlot;
      }
      const size_t group_count = std::min(group_count_raw, kGpuColorMaxGroupsPerSlot);
      assert(group_count <= kGpuColorMaxGroupsPerSlot &&
             "Color placement produced more symmetry groups than kGpuColorMaxGroupsPerSlot; raise the constant + "
             "Metal sibling together");
      any_color_group = true;
      const size_t gate_slot = mi * max_ci + ci;
      for (size_t gi = 0; gi < group_count; ++gi) {
        const uint8_t sym = group_symmetry[gi];
        ComplexFilterParam cfp;
        std::vector<uint8_t> local_bits;
        for (size_t k = 0; k < placement.predicates_.size(); ++k) {
          if (group_of[k] != gi) {
            continue;
          }
          if (local_bits.size() >= kDeviceFilterMaxOrClauses) {
            ILOG_ERROR(color_logger,
                       "GPU scene packing: color group (layer={}, crystal_id={}, symmetry={}) "
                       "has more than kDeviceFilterMaxOrClauses={} OR-summands — dropping the remainder rather "
                       "than overflowing color_bit_map.",
                       mi, setting.crystal_.id_, static_cast<int>(sym), kDeviceFilterMaxOrClauses);
            for (size_t kk = k; kk < placement.predicates_.size(); ++kk) {
              if (group_of[kk] == gi) {
                pack.degrade.or_summand_overflow += 1;
              }
            }
            break;
          }
          cfp.filters_.push_back({ { kInvalidId, placement.predicates_[k] } });
          local_bits.push_back(placement.bits_[k]);
        }
        FilterConfig fc{};
        fc.id_ = kInvalidId;
        fc.symmetry_ = sym;
        fc.action_ = FilterConfig::kFilterIn;
        fc.param_ = FilterParam{ cfp };
        DeviceFilterDesc top = detail::BuildDeviceFilterDesc(fc, proto, setting.crystal_.axis_);
        top.sub_desc_start = static_cast<uint32_t>(all_sub_descs.size());
        top.and_terms_start = static_cast<uint32_t>(and_term_counts_flat.size());
        detail::BuildComplexSubDescs(cfp, proto, top, all_sub_descs, and_term_counts_flat);
        const size_t color_slot = gate_slot * kGpuColorMaxGroupsPerSlot + gi;
        assert(color_slot < color_desc_region);
        color_descs[color_slot] = top;
        assert(local_bits.size() <= kDeviceFilterMaxOrClauses);
        const size_t bit_base = color_slot * kDeviceFilterMaxOrClauses;
        for (size_t s = 0; s < local_bits.size(); ++s) {
          color_bit_map[bit_base + s] = local_bits[s];
        }
      }
    }
  }

  pack.filters = std::move(descs);
  pack.colors = std::move(color_descs);
  pack.sub_descs = std::move(all_sub_descs);
  pack.and_term_counts = std::move(and_term_counts_flat);
  pack.component_bits = std::move(color_bit_map);
  pack.has_color_groups = any_color_group;
  return pack;
}

void GpuCrystalPack::Append(const Crystal& crystal, const ScatteringSetting* entry_setting, size_t reachable_hits) {
  const auto poly_off = static_cast<uint32_t>(poly_d.size());
  const auto tri_off = static_cast<uint32_t>(tri_area.size());
  const auto poly_cnt = crystal.PolygonFaceCount();
  const auto tri_cnt = detail::CountEntrySubTris(crystal.CfGeom());
  if (!poly_cnt || !tri_cnt) {
    shapes.push_back({ poly_off, 0, tri_off, 0 });
    return;
  }
  shapes.push_back({ poly_off, static_cast<uint32_t>(poly_cnt), tri_off, static_cast<uint32_t>(tri_cnt) });
  const auto* normals = crystal.GetPolygonFaceNormal();
  const auto* distances = crystal.GetPolygonFaceDist();
  poly_n.insert(poly_n.end(), normals, normals + 3 * poly_cnt);
  poly_d.insert(poly_d.end(), distances, distances + poly_cnt);
  const auto fn = detail::BuildDeviceGetFnBytes(crystal);
  assert(fn.size() == poly_cnt);
  poly_fn.insert(poly_fn.end(), fn.begin(), fn.end());
  std::vector<detail::EntrySubTri> sub(tri_cnt);
  detail::BuildEntrySubTris(crystal.CfGeom(), sub.data());
  if (entry_setting) {
    auto filter = FilterSpec::Create(entry_setting->filter_, crystal, entry_setting->crystal_.axis_, reachable_hits);
    detail::RestrictEntryAreas(crystal, filter.get(), sub.data(), sub.size());
  }
  for (const auto& tri : sub) {
    tri_vtx.insert(tri_vtx.end(), tri.v, tri.v + 9);
    tri_norm.insert(tri_norm.end(), tri.n, tri.n + 3);
    tri_area.push_back(tri.area);
    tri_to_poly.push_back(static_cast<uint16_t>(tri.face_id));
  }
}

uint32_t GpuBufferLayout::Reserve(size_t bytes) {
  const size_t offset = (size_ + 15u) & ~size_t{ 15u };
  const size_t extent = std::max<size_t>(bytes, 16u);
  if (offset > std::numeric_limits<uint32_t>::max() || extent > std::numeric_limits<uint32_t>::max() - offset) {
    throw std::length_error("GPU packed buffer exceeds 32-bit byte offset range");
  }
  size_ = offset + extent;
  return static_cast<uint32_t>(offset);
}
}  // namespace lumice
