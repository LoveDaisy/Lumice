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
void Optics(const presenter::OpticsSummary& optics, const std::vector<int>& faces, const char* key) {
  ImGui::PushID(key);
  ImGui::Text("n = %s", Number(optics.refractive_index).c_str());
  Readout("area", "A_P", optics.valid && optics.area_status == 0 ? Number(optics.area) : "unavailable");
  Readout("transmission", "T_P", optics.valid ? Number(optics.transmission) : "unavailable");
  const comp::Column columns[]{ { "face", "Face / interaction" }, { "optics", "Selected optics" } };
  comp::DrawRecords("interface_optics", { columns, 2 }, {}, [&](comp::RowCells& rows) {
    for (size_t i = 0; i < optics.interfaces.size(); ++i) {
      const auto& face = optics.interfaces[i];
      const std::string id = std::to_string(i);
      const char* interaction = i == 0 ? "entry" : i + 1 == faces.size() ? "exit" : "reflection";
      const std::string label = (i < faces.size() ? std::to_string(faces[i]) : "?") + " / " + interaction;
      rows.Row(id.c_str(), [&](comp::RowCells& row) {
        row.Text("face", label.c_str());
        row.Cell("optics", [&] {
          if (!face.reached) {
            ImGui::TextUnformatted("Not reached");
            return;
          }
          ImGui::Text("Incidence %s", Number(face.incidence * 180 / kInspectorPi, " deg").c_str());
          if (i > 0 && i + 1 < faces.size()) {
            ImGui::TextWrapped("%s", presenter::TirName(face.tir));
          }
          ImGui::Text("Factor %s", face.factor_available ? Number(face.factor).c_str() : "unavailable");
        });
      });
    }
  });
  if (optics.grazing_accuracy_note) {
    ImGui::TextWrapped("Near grazing: optical accuracy is qualified.");
  }
  ImGui::PopID();
}
void OpticalDiagnostics(const presenter::OpticsSummary& optics) {
  ImGui::Text("n=%s; valid=%d; area status=%d", Number(optics.refractive_index).c_str(), optics.valid,
              optics.area_status);
  for (size_t i = 0; i < optics.interfaces.size(); ++i) {
    ImGui::Text("Interface %d: discriminant %s", static_cast<int>(i),
                Number(optics.interfaces[i].discriminant).c_str());
  }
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
  const auto& curves = frame.model.Curves();
  const auto* selected = SelectedCurve(frame);
  const bool has_member =
      selected && selected->member_index >= 0 && selected->member_index < static_cast<int>(curves.members.size());
  const auto& faces = has_member ? curves.members[selected->member_index].faces : frame.input.faces;
  std::string word;
  for (int face : faces) {
    word += (word.empty() ? "" : " -> ") + std::to_string(face);
  }
  Readout("literal_path", "Literal path", word.empty() ? "unavailable" : word);
  const bool current = CurrentDetails(frame);
  const auto& details = frame.data.selected;
  const auto& decomposition = current && details.decomposition ? details.decomposition : frame.data.decomposition;
  if (decomposition) {
    Readout("wedge", "Equivalent wedge", Number(decomposition->wedge_angle * 180 / kInspectorPi, " deg"));
    Readout("decomposition", "Decomposition",
            decomposition->identity ? "identity" :
            decomposition->slab     ? "parallel slab" :
                                      "wedge");
  } else {
    ImGui::TextUnformatted("Path decomposition unavailable.");
  }
  ImGui::Separator();
  ImGui::TextUnformatted("Selected optical summary");
  if (current) {
    if (details.profile) {
      const auto& profile = *details.profile;
      Readout("rho", "log10 rho", Number(profile.log_rho.value / std::log(10.0)));
      Optics(profile.main, faces, "main");
      if (!profile.wavelengths.empty() && comp::DrawDisclosure("comparison_optics", "Comparison-index optics")) {
        for (size_t i = 0; i < profile.wavelengths.size(); ++i) {
          Optics(profile.wavelengths[i], faces, std::to_string(i).c_str());
        }
      }
    } else {
      ImGui::TextWrapped("No source-bound optical profile for this node. See Diagnostics.");
    }
    if (details.blur) {
      ImGui::TextUnformatted("Sky blur (1 sigma)");
      ImGui::TextWrapped("%s", details.blur->text.c_str());
    } else {
      ImGui::TextUnformatted("Sky blur unavailable. See Diagnostics.");
    }
    for (const auto& chromatic : details.chromatic) {
      const std::string label = chromatic.internal_index == -1 ?
                                    "Position dispersion" :
                                    "TIR separation / turn " + std::to_string(chromatic.internal_index);
      const std::string key = "chromatic_" + std::to_string(chromatic.internal_index);
      ImGui::PushID(key.c_str());
      ImGui::TextWrapped("%s: %s", label.c_str(),
                         chromatic.summary ? chromatic.summary->text.c_str() : "unavailable; see Diagnostics");
      ImGui::PopID();
    }
    if (details.chromatic.empty()) {
      ImGui::TextUnformatted("Dispersion unavailable. See Diagnostics.");
    }
  } else {
    ImGui::TextWrapped("%s", frame.model.Selection().arc ?
                                 "Selected-node details pending; previous pose's optics are not reused." :
                                 "Select a curve node to inspect its optics, blur and dispersion.");
  }
  if (comp::DrawDisclosure("terrain_claims", "Terrain Claims")) {
    Toggle("terrain", "Query D_P(u) critical points", frame.display.terrain, InspectorEdit::Kind::kTerrain, edits);
    if (frame.display.terrain) {
      ImGui::TextWrapped("Finite search is not a completeness certificate. Evidence details are in Diagnostics.");
      if (frame.data.terrain.empty()) {
        ImGui::TextUnformatted("Critical terrain pending / unavailable.");
      }
      for (const auto& claim : frame.data.terrain) {
        const bool refused =
            claim.state == presenter::EvidenceState::kRefused || claim.state == presenter::EvidenceState::kUnevaluated;
        const char* evidence = claim.state == presenter::EvidenceState::kCertified ? "Certified" :
                               claim.state == presenter::EvidenceState::kFinite    ? "Finite search" :
                               claim.state == presenter::EvidenceState::kRefused   ? "Refused" :
                                                                                     "Unevaluated";
        ImGui::TextWrapped("%s: %s", evidence, (refused ? claim.reason : claim.content).c_str());
      }
    }
  }
  if (!comp::DrawDisclosure("diagnostics", "Diagnostics")) {
    return;
  }
  ImGui::TextWrapped("%s", frame.status.c_str());
  if (!frame.data.note.empty()) {
    ImGui::TextWrapped("%s", frame.data.note.c_str());
  }
  ImGui::TextUnformatted("u-Sphere coverage");
  if (frame.data.sphere) {
    const auto& data = *frame.data.sphere;
    ImGui::TextWrapped("%s", data.boundary_status == 0 ? "Boundary ready" : data.boundary_message.c_str());
    ImGui::TextWrapped("%s", data.contour_status.c_str());
    ImGui::Text("Critical search status %d; coverage %s", data.critical_status,
                data.critical_coverage_certified ? "certified" :
                data.constant_field              ? "constant field" :
                                                   "uncertified");
    for (const auto& kink : data.kinks) {
      ImGui::TextWrapped("TIR step %d: coverage %d; status %d; failed seeds %d; %s", kink.step, kink.coverage,
                         kink.status, kink.failed_seeds, kink.note.c_str());
    }
    for (const auto& note : data.notes) {
      ImGui::TextWrapped("%s", note.c_str());
    }
  } else {
    ImGui::TextUnformatted(frame.busy ? "Sphere data pending" : "Sphere data unavailable / stopped");
  }
  if (curves.point_query_required) {
    ImGui::TextWrapped("Dimension 3: pick a real sky point. There is no forward locus to invent.");
  }
  if (curves.stop_requested) {
    ImGui::TextWrapped("Stopped trace: unprocessed members are unsearched, not empty-support proofs.");
  }
  if (decomposition) {
    Readout("fold_dot", "Fold dot", Number(decomposition->fold_dot));
  }
  if (selected) {
    Coverage(*selected);
  }
  if (!frame.data.point.traces.members.empty()) {
    ImGui::Text("Fiber: %d incomplete branches (not ordinary components)", frame.data.point.incomplete_branches);
    for (const auto& component : frame.data.point.components) {
      const std::string integral = component.integral ? Number(*component.integral) : "unavailable";
      ImGui::TextWrapped("Component %d/%d: left integral %s; skipped segments %d.", component.member_index,
                         component.component_index, integral.c_str(), component.skipped_segments);
    }
  }
  if (current) {
    Readout("detail_error", "Node call error", std::to_string(details.error));
    for (const auto& note : details.notes) {
      ImGui::TextWrapped("%s", note.c_str());
    }
    if (details.profile) {
      const auto& profile = *details.profile;
      ImGui::Text("Density flags=%u; geometry status=%d", profile.log_rho.flags, profile.geometry.status);
      Readout("inverse_j", "1/J",
              profile.geometry.status == 1 ? Number(profile.geometry.inverse_normal_jacobian) : "unavailable");
      Readout("curvature", "Lateral curvature",
              profile.geometry.status == 1 ? Number(profile.geometry.lateral_beta) : "unavailable");
      OpticalDiagnostics(profile.main);
      for (const auto& optics : profile.wavelengths) {
        OpticalDiagnostics(optics);
      }
    }
    for (const auto& chromatic : details.chromatic) {
      ImGui::Text("Chromatic turn %d: call error=%d", chromatic.internal_index, chromatic.error);
      if (chromatic.raw && chromatic.raw->available) {
        const auto& dx = chromatic.raw->dx;
        ImGui::Text("dx = (%s, %s, %s)", Number(dx[0]).c_str(), Number(dx[1]).c_str(), Number(dx[2]).c_str());
      }
    }
  }
  if (frame.display.terrain) {
    for (const auto& claim : frame.data.terrain) {
      ImGui::TextWrapped("Method: %s\nCoverage: %s", claim.method.c_str(), claim.coverage.c_str());
    }
  }
}
}  // namespace lumice::gui::views
