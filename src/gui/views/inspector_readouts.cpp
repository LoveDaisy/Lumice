#include "gui/views/inspector_drawing.hpp"

namespace lumice::gui::views {
namespace {
void Coverage(const presenter::Curve& curve, const std::string& label) {
  if (curve.tir) {
    const auto& arc = curve.tir->arc;
    ImGui::TextWrapped("%s: ends %s / %s.", label.c_str(), presenter::BoundaryEndName(arc.ends[0]),
                       presenter::BoundaryEndName(arc.ends[1]));
    return;
  }
  const auto& c = curve.coverage;
  ImGui::TextWrapped("%s: seed grid %d; closed %d; truncated %d; unresolved %d; failed seeds %d.", label.c_str(),
                     c.seed_grid_n, c.closed, c.budget_truncated, c.unresolved_singularities, c.failed_seeds);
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
void Optics(const presenter::OpticsSummary& optics, const std::vector<int>& faces, const char* key,
            const InspectorFrame* frame = nullptr, InspectorEdits* edits = nullptr) {
  ImGui::PushID(key);
  ImGui::Text("n = %s", Number(optics.refractive_index).c_str());
  Readout("area", "A_P", optics.AreaAvailable() ? Number(optics.area) : "unavailable");
  Readout("transmission", "T_P", optics.valid ? Number(optics.transmission) : "unavailable");
  const comp::Column columns[]{ { "face", "Face / interaction" }, { "optics", "Selected optics" } };
  comp::DrawRecords("interface_optics", { columns, 2 }, {}, [&](comp::RowCells& rows) {
    for (size_t i = 0; i < optics.interfaces.size(); ++i) {
      const auto& face = optics.interfaces[i];
      const std::string id = std::to_string(i);
      const char* interaction = faces.size() == 1     ? "external reflection" :
                                i == 0                ? "entry" :
                                i + 1 == faces.size() ? "exit" :
                                                        "reflection";
      const std::string label = StepLabel(faces, static_cast<int>(i)) + " / " + interaction;
      const bool interactive = frame && edits && frame->steps && StepFactorsSupported(*frame);
      const auto cell = [&](const char* column, const std::function<void()>& body, comp::RowCells& row) {
        const auto feedback = row.ObserveCell(column, body);
        if (!interactive || !feedback.submitted) {
          return;
        }
        if (feedback.hovered) {
          frame->steps->preview = static_cast<int>(i);
        }
        auto* ink = ImGui::GetWindowDrawList();
        const comp::CanvasRect box{ feedback.min, feedback.max };
        const auto clip_min = ink->GetClipRectMin(), clip_max = ink->GetClipRectMax();
        frame->steps->feedback.push_back([ink, box, clip_min, clip_max, step = static_cast<int>(i)](int preview) {
          if (step == preview) {
            ink->PushClipRect(clip_min, clip_max, true);
            ink->AddRect(box.min, box.max, kComparisonOrange, 0, 0, UiPx(1.5));
            ink->PopClipRect();
          }
        });
      };
      rows.Row(id.c_str(), [&](comp::RowCells& row) {
        cell(
            "face",
            [&] {
              ImGui::TextWrapped("%s", label.c_str());
              if (interactive) {
                const bool pinned = frame->display.pinned_step == static_cast<int>(i);
                const comp::Command pin{ "pin",   pinned ? "Unpin" : "Pin",
                                         nullptr, true,
                                         nullptr, comp::Command::Role::kAction,
                                         pinned,  "Pin one step; pin another to replace it. Hover to compare." };
                if (comp::DrawCommands("step", { &pin, 1 })) {
                  edits->push_back(ModeEdit(InspectorEdit::Kind::kPinStep, static_cast<int>(i)));
                }
              }
            },
            row);
        cell(
            "optics",
            [&] {
              if (!face.reached) {
                ImGui::TextUnformatted("Not reached");
                return;
              }
              ImGui::Text("Incidence %s", Number(face.incidence * 180 / kInspectorPi, " deg").c_str());
              if (i > 0 && i + 1 < faces.size()) {
                ImGui::TextWrapped("%s", presenter::TirName(face.tir));
              }
              ImGui::Text("Factor %s", face.factor_available ? Number(face.factor).c_str() : "unavailable");
            },
            row);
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

void DrawInspectorReadouts(const InspectorFrame& frame, InspectorEdits& edits) {
  const auto& curves = frame.model.Curves();
  const auto* selected = SelectedCurve(frame);
  const bool has_member =
      selected && selected->member_index >= 0 && selected->member_index < static_cast<int>(curves.members.size());
  const auto& faces = has_member ? curves.members[selected->member_index].faces : ActiveMemberFaces(frame);
  std::string word;
  for (int face : faces) {
    word += (word.empty() ? "" : " -> ") + std::to_string(face);
  }
  Readout("literal_path", "Literal path", word.empty() ? "unavailable" : word);
  if (frame.data.radial && frame.model.EffectiveSkeleton().family == presenter::Skeleton::kRandom) {
    const auto& data = *frame.data.radial;
    const auto& r = data.summary;
    const auto gaps = presenter::RadialGaps(data);
    ImGui::Separator();
    ImGui::TextUnformatted("Radial Summary");
    const int member = frame.data.active_member;
    const int multiplicity =
        member >= 0 && member < static_cast<int>(curves.members.size()) ? curves.members[member].multiplicity : 1;
    ImGui::TextWrapped("x%d equivalent paths; curve scale is ONE literal path (Haar SO(3) reference).", multiplicity);
    Readout("radial_corridor", "Corridor bounds [deg]",
            r.has_corridor_open ? Number(r.corridor_min_rad * 180 / kInspectorPi) + " .. " +
                                      Number(r.corridor_max_rad * 180 / kInspectorPi) :
                                  "unavailable");
    Readout("radial_optical", "Optical bounds [deg]",
            r.has_optical_domain ? Number(r.optical_min_rad * 180 / kInspectorPi) + " .. " +
                                       Number(r.optical_max_rad * 180 / kInspectorPi) :
                                   "unavailable");
    Readout("radial_gaps", "Gap Delta min / max [deg]",
            Number(gaps[0] * 180 / kInspectorPi) + " / " + Number(gaps[1] * 180 / kInspectorPi));
    ImGui::TextWrapped(
        "Coverage: lattice %d; optical %d; kept %d; refined %d; boundary complete %d; chromatic complete %d; stopped "
        "%d.",
        r.lattice_used, r.optical_samples, r.kept_samples, r.adaptive_refined, r.boundary_complete,
        r.chromatic_complete, r.stop_requested);
    ImGui::TextWrapped("Corridor bounds are finite-lattice extrema, not a continuous completeness certificate.");
    Readout("radial_delta", "Cursor delta [deg]", Number(frame.data.radial_delta_rad * 180 / kInspectorPi));
    if (frame.data.radial_bin >= 0 && frame.data.radial_bin < static_cast<int>(data.bins.size())) {
      const auto& b = data.bins[frame.data.radial_bin];
      Readout("radial_i", "I [power/sr]", Number(b.radiance));
      Readout("radial_a", "<A> / T_bar_A", Number(b.mean_area) + " / " + Number(b.effective_transmission));
      if (frame.display.rgb_transmission && r.wavelength_count > 0) {
        const int n = static_cast<int>(data.bins.size());
        Readout("radial_rgb", "I_R / I_B [power/sr]",
                Number(data.wavelength_bins[frame.data.radial_bin].radiance) + " / " +
                    Number(data.wavelength_bins[(r.wavelength_count - 1) * n + frame.data.radial_bin].radiance));
      }
    }
    ImGui::TextUnformatted("Radial Features");
    const comp::Column columns[]{ { "feature", "Feature" }, { "delta", "delta [deg]" } };
    comp::DrawRecords("radial_features", { columns, 2 }, {}, [&](comp::RowCells& rows) {
      for (int i = 0; i < static_cast<int>(data.features.size()); ++i) {
        const auto& f = data.features[i].value;
        const auto key = std::to_string(i);
        rows.Row(key.c_str(), [&](comp::RowCells& row) {
          row.Cell("feature", [&] {
            const auto label = presenter::RadialFeatureLabel(data, i);
            const comp::Command command{ "select",
                                         label.c_str(),
                                         nullptr,
                                         true,
                                         nullptr,
                                         comp::Command::Role::kAction,
                                         i == frame.data.radial_feature };
            if (comp::DrawCommands("radial_feature", { &command, 1 })) {
              edits.push_back(ModeEdit(InspectorEdit::Kind::kRadialCursor, i));
            }
            std::string tooltip = label;
            if (f.has_chromatic_match) {
              tooltip += " / Red=" + Number(f.delta_red_rad * 180 / kInspectorPi) +
                         " / Blue=" + Number(f.delta_blue_rad * 180 / kInspectorPi);
            }
            if (f.kind == 0) {
              tooltip += " / Point mass=" + Number(f.mass);
            }
            comp::ItemTooltip(tooltip.c_str());
          });
          row.Text("delta", Number(f.delta_rad * 180 / kInspectorPi).c_str());
        });
      }
    });
    if (frame.data.radial_node && RadialMode(frame)) {
      const auto& node = *frame.data.radial_node;
      Readout("radial_u", "Witness u", Number(node.u[0]) + ", " + Number(node.u[1]) + ", " + Number(node.u[2]));
      if (frame.data.selected.expansion) {
        const auto& e = *frame.data.selected.expansion;
        for (int i = 0; i < e.interface_count; ++i) {
          ImGui::Text("F%d interface factor = %s", i < static_cast<int>(faces.size()) ? faces[i] : -1,
                      Number(e.interface_factors[i]).c_str());
        }
      }
    }
  }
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
  if (selected && frame.model.Selection().arc) {
    const auto cursor = *frame.model.Selection().arc;
    const auto& node = selected->nodes[cursor.node];
    Readout("native_node", "Native node", std::to_string(cursor.curve) + " / " + std::to_string(cursor.node));
    if (selected->tir) {
      const auto& boundary = selected->tir->nodes[cursor.node];
      ImGui::TextWrapped("%s", presenter::InspectorCurveLabel(*selected, 0).c_str());
      ImGui::TextWrapped("Local sheet rho*A*T/|J| (dq); not BandSum or line density.");
      if (comp::DrawDisclosure("tir_sheet_details", "TIR sheet details")) {
        Readout("tir_q", "Free angles [rad]", Number(boundary.q[0]) + ", " + Number(boundary.q[1]));
        Readout("tir_residual", "Critical residual", Number(boundary.residual));
        Readout("tir_margin", "Corridor margin", Number(boundary.corridor_margin));
        const auto found = frame.data.profiles.find(cursor.curve);
        if (found != frame.data.profiles.end()) {
          const auto& profile = found->second;
          ImGui::TextWrapped("Profile prefix %d / %d%s; source ends %s / %s.", profile.completed_nodes,
                             static_cast<int>(selected->nodes.size()), profile.profile_stopped ? " (stopped)" : "",
                             presenter::BoundaryEndName(selected->tir->arc.ends[0]),
                             presenter::BoundaryEndName(selected->tir->arc.ends[1]));
          if (cursor.node < static_cast<int>(profile.sheet_geometry.size())) {
            const int geometry = profile.sheet_geometry[cursor.node];
            Readout("tir_sheet", "Local sheet geometry",
                    geometry == LUMICE_ANALYZE_SHEET_AVAILABLE  ? "regular" :
                    geometry == LUMICE_ANALYZE_SHEET_DEGENERATE ? "rank-degenerate (density unavailable)" :
                                                                  "unavailable");
          }
          if (current && details.profile) {
            const auto& p = *details.profile;
            Readout("tir_inverse", "1/|J|",
                    p.geometry.status == 1 ? Number(p.geometry.inverse_normal_jacobian) : "unavailable");
            const auto sample = presenter::InspectorSample(*selected, profile, cursor.node, true);
            const double log_total = sample.log_values[4];
            Readout("tir_local", "log10 local rho*A*T/|J|",
                    log_total == -INFINITY ? "0 (log = -inf)" : Number(log_total));
            Readout("tir_density_flags", "Density flags",
                    std::to_string(p.rho.flags) + " / " + std::to_string(p.log_rho.flags));
          }
        }
        ImGui::TextWrapped(
            "Reference n only; no spectral retracing. Positive dq is toward total reflection, not a brighter side.");
      }
    }
    Readout("pose", "Euler pose [rad]",
            Number(node.param[0]) + ", " + Number(node.param[1]) + ", " + Number(node.param[2]));
  }
  if (const auto* e = HighlightedEvent(frame)) {
    ImGui::TextWrapped("%s", SpectralLabel(*e, frame.input.wavelength_indices.size()).c_str());
  }
  if (const auto* section = CurrentCollapsed(frame)) {
    const auto& summary = section->summary;
    Readout("fiber_integral", "Whole-fiber AT integral", Number(summary.integral));
    Readout("fiber_density", "Measure-weighted arc density", Number(summary.line_density));
    const bool complete = summary.available && !summary.budget_truncated;
    Readout("fiber_area_average", "Whole-fiber area average <A>",
            complete ? Number(summary.area_average) : "unavailable / incomplete");
    Readout("fiber_effective_transmission", "Effective transmission <AT>/<A>",
            complete ? Number(summary.effective_transmission) : "unavailable / incomplete");
    if (frame.display.rgb_transmission) {
      for (size_t i = 0; i < section->wavelength_integrals.size(); ++i) {
        const auto& s = section->wavelength_integrals[i];
        const bool available = s.available && !s.budget_truncated;
        ImGui::Text("%s whole-fiber AT integral = %s",
                    SpectralName(static_cast<int>(i), frame.input.wavelength_indices.size()),
                    available ? Number(s.integral).c_str() : "unavailable / incomplete");
        ImGui::TextWrapped("Whole-fiber <A> = %s; effective transmission <AT>/<A> = %s",
                           available ? Number(s.area_average).c_str() : "unavailable / incomplete",
                           available ? Number(s.effective_transmission).c_str() : "unavailable / incomplete");
      }
    }
    ImGui::TextWrapped("%s (%d open lobes on fiber)%s",
                       summary.budget_truncated              ? "Incomplete fiber / diagnostic crystal" :
                       selected && selected->collapsed_fiber ? "Selected fiber crystal" :
                       summary.is_plateau                    ? "Full-circle plateau witness" :
                       summary.witness_open                  ? "Dominant witness" :
                                                               "Whole fiber closed / no witness ray",
                       summary.open_lobe_count, summary.budget_truncated ? " / incomplete numerical evidence" : "");
    ImGui::TextWrapped(
        "Inspect Fiber reveals the full Q^2 roll cross-section. A, T, AT and per-face optics below describe one "
        "crystal.");
  }
  ImGui::Separator();
  ImGui::TextUnformatted("Selected optical summary");
  if (current) {
    if (details.profile) {
      const auto& profile = *details.profile;
      Readout("rho", "log10 rho", Number(profile.log_rho.value / std::log(10.0)));
      if (selected && profile.geometry.status == 5 && !selected->collapsed_fiber) {
        Readout("geometry_pole", "Geometry", presenter::InspectorPoleContext(*selected));
      }
      Optics(profile.main, faces, "main", &frame, &edits);
      if (CurrentCollapsed(frame)) {
        Readout("single_at", "Single crystal AT",
                profile.main.AreaAvailable() ? Number(profile.main.area * profile.main.transmission) : "unavailable");
      }
      if (frame.display.rgb_transmission) {
        ImGui::TextUnformatted("Single-pose red/blue comparison");
        for (size_t i = 0; i < profile.wavelengths.size(); ++i) {
          const auto& o = profile.wavelengths[i];
          ImGui::Text("%s n=%s: A=%s / T=%s", SpectralName(static_cast<int>(i), frame.input.wavelength_indices.size()),
                      Number(o.refractive_index).c_str(), o.AreaAvailable() ? Number(o.area).c_str() : "unavailable",
                      o.valid ? Number(o.transmission).c_str() : "unavailable");
        }
      }
      if (!profile.wavelengths.empty() && comp::DrawDisclosure("comparison_optics", "Comparison-index optics")) {
        for (size_t i = 0; i < profile.wavelengths.size(); ++i) {
          Optics(profile.wavelengths[i], faces, std::to_string(i).c_str());
        }
      }
    } else {
      ImGui::TextWrapped("No source-bound optical profile for this node. See Diagnostics.");
    }
    if (details.blur) {
      ImGui::TextWrapped("%s", details.blur->text.c_str());
    } else {
      ImGui::TextWrapped("Sky blur unavailable. See Diagnostics.");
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
                                 "Loading node details..." :
                                 "Select a curve node to inspect its optics, blur and dispersion.");
  }
  if (comp::DrawDisclosure("terrain_claims", "Terrain Claims")) {
    Toggle("terrain", "Query D_P(u) critical points", frame.display.terrain, InspectorEdit::Kind::kTerrain, edits);
    if (frame.display.terrain) {
      ImGui::TextWrapped("Search coverage and numerical details are in Diagnostics.");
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
  ImGui::TextUnformatted("Q^2 mechanism boundaries");
  if (!curves.boundaries_attempted) {
    ImGui::TextUnformatted(frame.busy ? "Boundary trace pending" : "Boundary trace unsearched / stopped");
  } else if (curves.boundaries.empty()) {
    ImGui::TextUnformatted("Boundary contours require a two-free-axis reference manifold.");
  }
  for (const auto& trace : curves.boundaries) {
    const auto& c = trace.info.coverage;
    ImGui::TextWrapped(
        "Member %d: %s; C API error %d; %d pieces; axes %d/%d; grid %d, eval %d, corridor eval %d; "
        "unresolved %d, degenerate %d, failed projections %d.",
        trace.member_index, presenter::BoundaryStatusName(trace.info.status), trace.error, trace.info.piece_count,
        trace.info.free_axes[0], trace.info.free_axes[1], c.grid_n, c.evaluations, c.corridor_evaluations,
        c.unresolved_cells, c.degenerate_cells, c.failed_projections);
    ImGui::TextWrapped(
        "Finite sampled search, not complete; zero pieces means no sampled segments, not absent support.");
  }
  if (frame.display.ShowGrazing()) {
    ImGui::TextUnformatted("Q^2 grazing optical limits (read-only)");
    ImGui::TextWrapped("Finite aperture ignored; partial reflections allowed. No ray, flux or Profile is implied.");
    if (const auto reason = presenter::InspectorGrazingUnavailable(frame.input, frame.model)) {
      ImGui::TextWrapped("%s", reason);
    } else {
      ImGui::TextWrapped(
          "Entry Grazing: %s. Exit Grazing: %s.",
          presenter::InspectorGrazingStatus(frame.data.grazing.get(), LUMICE_ANALYZE_ENTRY_GRAZING, frame.busy).c_str(),
          presenter::InspectorGrazingStatus(frame.data.grazing.get(), LUMICE_ANALYZE_EXIT_GRAZING, frame.busy).c_str());
    }
    if (frame.data.grazing) {
      for (const auto& trace : frame.data.grazing->reports) {
        const auto& c = trace.info.coverage;
        ImGui::TextWrapped(
            "Member %d: %s; C API error %d; %d pieces; axes %d/%d; grid %d, eval %d; "
            "unresolved %d, degenerate %d, failed projections %d.",
            trace.member_index, presenter::BoundaryStatusName(trace.info.status), trace.error, trace.info.piece_count,
            trace.info.free_axes[0], trace.info.free_axes[1], c.grid_n, c.evaluations, c.unresolved_cells,
            c.degenerate_cells, c.failed_projections);
      }
    }
    ImGui::TextWrapped(
        "Finite sampled search; small loops and tangencies may be missed. "
        "Parallel slab entry/exit limits coincide and are reported as Entry Grazing only.");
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
    for (size_t wave = 0; wave < data.wavelength_kinks.size(); ++wave) {
      for (const auto& kink : data.wavelength_kinks[wave]) {
        ImGui::TextWrapped("n=%s TIR step %d: coverage %d; status %d; %s",
                           Number(frame.input.wavelength_indices[wave]).c_str(), kink.step, kink.coverage, kink.status,
                           kink.note.c_str());
      }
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
  if (selected && frame.model.Selection().arc) {
    Coverage(*selected, presenter::InspectorCurveLabel(curves.curves, frame.model.Selection().arc->curve));
  }
  if (!frame.data.point.traces.members.empty()) {
    ImGui::Text("Fiber: %d incomplete branches (not ordinary components)", frame.data.point.incomplete_branches);
    for (const auto& member : frame.data.point.traces.members) {
      if (!member.fiber_info) {
        continue;
      }
      std::string literal;
      for (int face : member.faces) {
        literal += (literal.empty() ? "" : " -> ") + std::to_string(face);
      }
      const auto& info = *member.fiber_info;
      ImGui::TextWrapped("Literal member %s: %s", literal.c_str(), presenter::FiberReachabilityMessage(info).c_str());
      ImGui::TextWrapped("Sampled bands: optical %d; closed corridor %d; zero transmission %d.",
                         info.optical_band_count, info.closed_corridor_band_count, info.zero_transmission_band_count);
    }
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
      if (selected && !selected->collapsed_fiber) {
        const auto& geometry = profile.geometry;
        const bool available = geometry.status == 1;
        if (selected->kind == LUMICE_ANALYZE_CAUSTIC_2D) {
          Readout("curvature", "Lateral beta (signed)", available ? Number(geometry.lateral_beta) : "unavailable");
          Readout("fold_concentration", "Fold concentration (free Euler dq)",
                  geometry.status == 5 ? presenter::InspectorPoleContext(*selected) :
                  available            ? Number(geometry.fold_concentration) :
                                         "unavailable");
        } else if (selected->kind == LUMICE_ANALYZE_FAMILY_1D) {
          Readout("inverse_speed", "1/sigma1",
                  geometry.status == 5 ? presenter::InspectorPoleContext(*selected) :
                  available            ? Number(geometry.inverse_normal_jacobian) :
                                         "unavailable");
        } else if (selected->kind == LUMICE_ANALYZE_SKY_FIBER) {
          Readout("inverse_j", "1/J",
                  geometry.status == 5 ? presenter::InspectorPoleContext(*selected) :
                  available            ? Number(geometry.inverse_normal_jacobian) :
                                         "unavailable");
        }
      }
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
