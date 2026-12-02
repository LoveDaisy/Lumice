#include "gui/views/inspector_drawing.hpp"

namespace lumice::gui::views {
namespace {
void SkeletonControls(const InspectorFrame& frame, InspectorEdits& edits) {
  ImGui::TextUnformatted("Reference skeleton (does not change the density)");
  const auto skeleton = frame.model.EffectiveSkeleton().family;
  const char* keys[]{ "random", "plate", "column", "parry", "lowitz" };
  const comp::Command follow{ "follow",
                              "Follow recommendation",
                              nullptr,
                              true,
                              nullptr,
                              comp::Command::Role::kChoice,
                              !frame.model.HasSkeletonOverride() };
  if (comp::DrawCommands("recommendation", { &follow, 1 })) {
    edits.push_back(ModeEdit(InspectorEdit::Kind::kFollow, 0));
  }
  for (int row = 0; row < 2; ++row) {
    comp::Command choices[3];
    const int begin = row * 3, count = std::min(3, 5 - begin);
    for (int j = 0; j < count; ++j) {
      const auto family = static_cast<presenter::Skeleton>(begin + j);
      choices[j] = { keys[begin + j],
                     presenter::SkeletonName(family),
                     nullptr,
                     true,
                     nullptr,
                     comp::Command::Role::kChoice,
                     frame.model.HasSkeletonOverride() && skeleton == family };
    }
    if (auto command = comp::DrawCommands(row == 0 ? "skeleton_first" : "skeleton_second",
                                          { choices, static_cast<size_t>(count) })) {
      for (int i = 0; i < 5; ++i) {
        if (*command == keys[i]) {
          edits.push_back(ModeEdit(InspectorEdit::Kind::kSkeleton, i));
        }
      }
    }
  }
}
void Layers(const InspectorFrame& frame, InspectorEdits& edits) {
  const comp::Column columns[]{ { "layer", "Native curve layer" },
                                { "graphics", "Visible", ImGuiTableColumnFlags_WidthFixed, 72 } };
  const char* keys[]{ "family", "caustic", "collapsed", "fiber" };
  const char* names[]{ "Family", "Caustic", "Collapsed", "Fiber" };
  comp::DrawRecords("native_layers", { columns, 2 }, {}, [&](comp::RowCells& rows) {
    for (int i = 0; i < 4; ++i) {
      rows.Row(keys[i], [&](comp::RowCells& row) {
        row.Text("layer", names[i]);
        const auto state = frame.model.LayerVisible(static_cast<presenter::CurveLayer>(i)) ? comp::SwitchState::kOn :
                                                                                             comp::SwitchState::kOff;
        if (auto changed = comp::DrawLayerSwitches(row, "visible", { "graphics", state },
                                                   { "absent", comp::SwitchState::kAbsent })) {
          auto edit = ModeEdit(InspectorEdit::Kind::kLayer, i);
          edit.enabled = changed->proposed;
          edits.push_back(edit);
        }
      });
    }
  });
}
void Coverage(const presenter::Curve& curve) {
  const auto& c = curve.coverage;
  ImGui::TextWrapped("%s: seed grid %d; closed %d; truncated %d; unresolved %d; failed seeds %d.",
                     presenter::CurveName(curve.kind), c.seed_grid_n, c.closed, c.budget_truncated,
                     c.unresolved_singularities, c.failed_seeds);
  ImGui::TextDisabled("Finite search, not a completeness certificate.");
  if (curve.fiber_branch) {
    const auto& b = *curve.fiber_branch;
    ImGui::TextWrapped("Fiber component %d: incomplete %d; branch status %d; reason %d; cause %d.", b.component_index,
                       b.incomplete, b.status, b.reason, b.cause);
  }
  for (const auto& event : curve.events) {
    ImGui::TextWrapped("%s at %s rad; detail %d", event.label.c_str(), Number(event.value.arclength).c_str(),
                       event.value.detail_index);
  }
}
void Optics(const presenter::OpticsSummary& optics, const char* key) {
  ImGui::PushID(key);
  Readout("index", "Refractive index", Number(optics.refractive_index));
  Readout("area", "A_P",
          optics.valid && optics.area_status == 0 ? Number(optics.area) :
                                                    "unavailable; area status=" + std::to_string(optics.area_status));
  Readout("transmission", "T_P", optics.valid ? Number(optics.transmission) : "unavailable");
  const comp::Column columns[]{ { "face", "Interface" }, { "state", "Reflection state" }, { "factor", "Factor" } };
  comp::DrawRecords("interface_optics", { columns, 3 }, {}, [&](comp::RowCells& rows) {
    for (int i = 0; i < static_cast<int>(optics.interfaces.size()); ++i) {
      const auto& face = optics.interfaces[i];
      const std::string id = std::to_string(i);
      rows.Row(id.c_str(), [&](comp::RowCells& row) {
        row.Text("face", id.c_str());
        row.Text("state", face.reached ? presenter::TirName(face.tir) : "not reached");
        row.Text("factor", face.factor_available ? Number(face.factor).c_str() : "unavailable");
        row.Detail("state", "Incidence / discriminant", [&] {
          ImGui::Text("incidence %s rad; disc %s", Number(face.incidence).c_str(), Number(face.discriminant).c_str());
        });
      });
    }
  });
  if (optics.grazing_accuracy_note) {
    ImGui::TextWrapped("Near grazing: inspect the optical accuracy qualification.");
  }
  ImGui::PopID();
}
}  // namespace

void DrawInspectorOverlayControls(const InspectorFrame& frame, InspectorEdits& edits) {
  SkeletonControls(frame, edits);
  Layers(frame, edits);
  Toggle("blur", "Blur", frame.display.blur, InspectorEdit::Kind::kBlur, edits);
  ImGui::SameLine();
  Toggle("chromatic", "Dispersion", frame.display.chromatic, InspectorEdit::Kind::kChromatic, edits);
}

void DrawInspectorReadouts(const InspectorFrame& frame, InspectorEdits& edits) {
  DrawInspectorOverlayControls(frame, edits);
  const auto* selected_curve = SelectedCurve(frame);
  const bool can_link = selected_curve && selected_curve->layer != presenter::CurveLayer::kFiber;
  const comp::Command fiber{ "expand", "Expand selected Fiber", nullptr, can_link, "Select an exact arc node first" };
  if (comp::DrawCommands("fiber_query", { &fiber, 1 })) {
    edits.push_back(ModeEdit(InspectorEdit::Kind::kFiber, 0));
  }
  ImGui::Separator();
  ImGui::TextWrapped("%s", frame.status.c_str());
  const comp::Command query[]{ { "stop", "Stop", nullptr, frame.busy, "No running query" }, { "retry", "Retry path" } };
  if (auto command = comp::DrawCommands("query", { query, 2 })) {
    edits.push_back(ModeEdit(*command == "stop" ? InspectorEdit::Kind::kCancel : InspectorEdit::Kind::kRetry, 0));
  }
  const auto& curves = frame.model.Curves();
  if (curves.point_query_required) {
    ImGui::TextWrapped("Dimension 3: pick a real sky point. There is no forward locus to invent.");
  }
  if (curves.stop_requested) {
    ImGui::TextWrapped("Stopped trace: unprocessed members are unsearched, not empty-support proofs.");
  }
  if (!frame.data.note.empty()) {
    ImGui::TextWrapped("%s", frame.data.note.c_str());
  }
  if (frame.data.decomposition) {
    const auto& d = *frame.data.decomposition;
    Readout("wedge", "Equivalent wedge", Number(d.wedge_angle * 180 / kInspectorPi, " deg"));
    Readout("slab", "Slab / identity", std::to_string(d.slab) + " / " + std::to_string(d.identity));
    Readout("fold_dot", "Fold dot", Number(d.fold_dot));
  }
  if (frame.model.Selection().sky) {
    const auto& sky = *frame.model.Selection().sky;
    Readout("sky", "Sky direction", Number(sky[0]) + ", " + Number(sky[1]) + ", " + Number(sky[2]));
  }
  const auto* selected = SelectedCurve(frame);
  if (selected) {
    Coverage(*selected);
  }
  if (!frame.data.point.traces.members.empty()) {
    ImGui::Text("Fiber diagnostics: %d incomplete branches (not ordinary components)",
                frame.data.point.incomplete_branches);
    const comp::Column columns[]{ { "component", "Component" },
                                  { "integral", "Left integral" },
                                  { "gaps", "Skipped segments" } };
    comp::DrawRecords("fiber_components", { columns, 3 }, {}, [&](comp::RowCells& rows) {
      for (const auto& component : frame.data.point.components) {
        const std::string key =
            std::to_string(component.member_index) + "/" + std::to_string(component.component_index);
        rows.Row(key.c_str(), [&](comp::RowCells& row) {
          row.Text("component", key.c_str());
          row.Text("integral", component.integral ? Number(*component.integral).c_str() : "unavailable");
          row.Text("gaps", std::to_string(component.skipped_segments).c_str());
        });
      }
    });
  }
  if (CurrentDetails(frame)) {
    const auto& details = frame.data.selected;
    if (details.error != LUMICE_OK) {
      Readout("detail_error", "Node call error", std::to_string(details.error));
    }
    for (const auto& note : details.notes) {
      ImGui::TextWrapped("%s", note.c_str());
    }
    if (details.profile) {
      const auto& profile = *details.profile;
      Readout("rho", "log rho", Number(profile.log_rho.value) + "; flags=" + std::to_string(profile.log_rho.flags));
      Readout("geometry", "Geometry status", std::to_string(profile.geometry.status));
      Readout("inverse_j", "1/J",
              profile.geometry.status == 1 ? Number(profile.geometry.inverse_normal_jacobian) : "unavailable");
      Readout("curvature", "Lateral curvature",
              profile.geometry.status == 1 ? Number(profile.geometry.lateral_beta) : "unavailable");
      Optics(profile.main, "main");
      const comp::Column columns[]{
        { "n", "Explicit n" }, { "t", "T_P" }, { "area", "A_P" }, { "details", "Interfaces" }
      };
      comp::DrawRecords("wavelength_comparison", { columns, 4 }, {}, [&](comp::RowCells& rows) {
        for (int i = 0; i < static_cast<int>(profile.wavelengths.size()); ++i) {
          const auto& optics = profile.wavelengths[i];
          const auto key = std::to_string(i);
          rows.Row(key.c_str(), [&](comp::RowCells& row) {
            row.Text("n", Number(optics.refractive_index).c_str());
            row.Text("t", optics.valid ? Number(optics.transmission).c_str() : "unavailable");
            row.Text("area", optics.area_status == 0 ? Number(optics.area).c_str() : "unavailable");
            row.Detail("details", "Per-face optics", [&] { Optics(optics, key.c_str()); });
          });
        }
      });
    } else {
      ImGui::TextWrapped("No source-bound profile for this node.");
    }
    if (details.blur) {
      Readout("blur_summary", "Sky blur", details.blur->text);
      Readout("sigma_perp", "sigma_perp",
              details.blur->perpendicular_deg ? Number(*details.blur->perpendicular_deg, " deg") : "unavailable");
      Readout("sigma_parallel", "sigma_parallel",
              details.blur->parallel_deg ? Number(*details.blur->parallel_deg, " deg") : "unavailable");
    }
    for (const auto& chromatic : details.chromatic) {
      const std::string label = chromatic.internal_index == -1 ?
                                    "Position dispersion" :
                                    "TIR separation / turn " + std::to_string(chromatic.internal_index);
      const std::string key = "chromatic_" + std::to_string(chromatic.internal_index);
      Readout(
          key.c_str(), label.c_str(),
          chromatic.summary ? chromatic.summary->text : "unavailable; call error=" + std::to_string(chromatic.error));
      if (chromatic.raw && chromatic.raw->available) {
        const auto& dx = chromatic.raw->dx;
        ImGui::Text("dx = (%s, %s, %s)", Number(dx[0]).c_str(), Number(dx[1]).c_str(), Number(dx[2]).c_str());
      }
    }
  } else if (frame.model.Selection().arc) {
    ImGui::TextWrapped("Selected-node details pending; previous pose's optical readouts are not reused.");
  }
  Toggle("terrain", "D_P(u) critical-point claims", frame.display.terrain, InspectorEdit::Kind::kTerrain, edits);
  if (frame.display.terrain) {
    if (frame.data.terrain.empty()) {
      ImGui::TextWrapped("Critical terrain pending / unavailable.");
    }
    for (const auto& claim : frame.data.terrain) {
      ImGui::TextWrapped("%s", presenter::SummarizeClaim(claim).c_str());
    }
  }
}
}  // namespace lumice::gui::views
