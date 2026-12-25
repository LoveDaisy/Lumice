"""Check the pre-display partition against separate physical-filter renders."""
import platform
import ctypes as c
import json
from contextlib import contextmanager
from pathlib import Path

import numpy as np
import pytest

from test.e2e import capi_runner as api

pytestmark = pytest.mark.slow
EXAMPLE = Path(__file__).resolve().parents[2] / "examples/colors_exclusive.json"
FloatPlane = c.POINTER(c.c_float)


class Assignment(c.Structure):
    _fields_ = [("xyz", FloatPlane * 3), ("count", c.c_int), ("y", FloatPlane * 16),
                ("created", c.c_uint * 16), ("defeated", c.c_uint * 16)]


class Display(c.Structure):
    _fields_ = [("rgb", c.c_float * 3), ("visible", c.c_int), ("solo", c.c_int)]


def color_function(lib, name, *argtypes):
    # Bind a private function pointer, not the attribute cached on capi_runner's CDLL.
    return c.CFUNCTYPE(c.c_int, c.c_void_p, *argtypes)((name, lib))


def get_assignment(lib, frame, rows, count):
    fn = color_function(lib, "LUMICE_FrameGetColorAssignment", c.POINTER(Assignment), c.c_int)
    return fn(frame, rows, count)


def scene():
    doc = json.loads(EXAMPLE.read_text())
    doc["render"][0]["resolution"] = [96, 48]
    doc["scene"]["ray_num"] = 12000
    return doc


@contextmanager
def simulate(tmp_path, doc, backend=0):
    lib = api._load_lib()
    path = tmp_path / "colors.json"
    path.write_text(json.dumps(doc))
    cfg = api.LUMICE_ServerConfig(1, 137, backend)
    server = lib.LUMICE_CreateServerEx(c.byref(cfg))
    assert server
    try:
        api._commit_and_wait_drained(lib, server, path, 0, 30)
        route = api._read_backend_routing(lib, server, [])
        assert route == (("legacy", "metal", "cuda")[backend], False), route
        yield lib, server
    finally:
        lib.LUMICE_DestroyServer(server)


def read(lib, server, index=0):
    with api._result_frame(lib, server) as frame:
        raw = (api.LUMICE_RawXyzResult * 2)()
        rows = (Assignment * 2)()
        assert lib.LUMICE_FrameGetRawXyz(frame, raw, 2) == 0
        assert get_assignment(lib, frame, rows, 2) == 0
        a, r = rows[index], raw[index]
        assert r.has_valid_data
        xyz = api._copy_xyz_plane(r, index, "colors").reshape(-1, 3)
        if not a.xyz[0]:
            return xyz
        n = len(xyz)
        natural = np.stack([np.ctypeslib.as_array(channel, (n,)) for channel in a.xyz], axis=1)
        y = [np.ctypeslib.as_array(a.y[i], (n,)).copy() for i in range(a.count)]
        np.testing.assert_allclose(natural[:, 1] + sum(y), xyz[:, 1], rtol=2e-5, atol=1e-7)
        images = []
        composite = color_function(lib, "LUMICE_FrameGetComposite", c.POINTER(api.LUMICE_RenderResult), c.c_int)
        for fn in (lib.LUMICE_FrameGetRender, composite):
            result = (api.LUMICE_RenderResult * 2)()
            assert fn(frame, result, 2) == 0 and result[index].img_buffer
            images.append(c.string_at(result[index].img_buffer, n * 3))
        return xyz, natural, y, a.defeated[:a.count], a.created[:a.count], r.epoch, *images


def test_partition_and_live_display(tmp_path):
    doc = scene()
    with simulate(tmp_path, doc) as session:
        lib, server = session
        xyz, natural, y, ties, ids, epoch, mono, initial = read(*session)
        assert ids == [2, 1] and ties == [0, 0]
        assert np.any((natural[:, 1] > 0) & (y[0] > 0) & (y[1] > 0))
        display = (Display * 2)(Display((1, 1, 0), 1, 0), Display((1, 0, 0), 1, 0))
        set_colors = color_function(lib, "LUMICE_SetRaypathColors", c.POINTER(Display), c.c_int,
                                    c.POINTER(c.c_int), c.c_int)
        set_natural_visible = color_function(lib, "LUMICE_SetNaturalVisible", c.c_int)
        previous = initial
        crossing = (y[0] > 0) & (y[1] > 0)
        for mode, hide, solo in [(2, False, False), (2, True, False), (1, False, True), (0, False, False)]:
            display[0].visible = int(not hide)
            display[1].solo = int(solo)
            if solo:
                display[1].rgb[:] = [0, 0, 1]
            assert set_colors(server, display, 2, (c.c_int * 2)(1, 0), mode) == 0
            now = read(*session)
            assert now[5] == epoch and now[6] == mono and now[-1] != previous
            if previous is initial:
                # The only edit was stacking. It can affect crossings only.
                changed = (np.frombuffer(initial, np.uint8) != np.frombuffer(now[-1], np.uint8)).reshape(-1, 3).any(1)
                assert changed.any() and not changed[~crossing].any()
            previous = now[-1]
            for i, plane in enumerate((xyz, natural, y)):
                np.testing.assert_array_equal(now[i], plane)
        assert set_natural_visible(server, 0) == 0
        hidden = read(*session)
        assert hidden[-1] != previous and hidden[5] == epoch
        np.testing.assert_array_equal(hidden[1], natural)
    classes = doc["raypath_color"]["classes"]
    classes.pop(0)
    with simulate(tmp_path, doc) as session:
        deleted = read(*session)
        np.testing.assert_allclose(deleted[2][0], y[0] + y[1], rtol=2e-6)
    classes.clear()
    with simulate(tmp_path, doc) as session:
        unpainted = read(*session)
        np.testing.assert_array_equal(unpainted[1], xyz)
        assert unpainted[-1] == unpainted[-2]
    del doc["raypath_color"]
    with simulate(tmp_path, doc) as session:
        np.testing.assert_array_equal(read(*session), xyz)


def test_live_frame_survives_recommit(tmp_path):
    doc = scene()
    with simulate(tmp_path, doc) as (lib, server), api._result_frame(lib, server) as old:
        held = Assignment()
        assert get_assignment(lib, old, c.byref(held), 1) == 0
        assert held.count == 2
        original = np.ctypeslib.as_array(held.y[0], (96 * 48,)).copy()
        assert original.any()
        doc["raypath_color"]["classes"].clear()
        path = tmp_path / "new.json"
        path.write_text(json.dumps(doc))
        api._commit_and_wait_drained(lib, server, path, 0, 30)
        assert not read(lib, server)[2]
        np.testing.assert_array_equal(np.ctypeslib.as_array(held.y[0], original.shape), original)


@pytest.mark.parametrize("predicate", [dict(type="entry_exit", exit=5),
                                        dict(type="entry_exit", min_len=3)],
                         ids=["exit-face", "path-length"])
def test_physical_filter_oracle(tmp_path, predicate):
    doc = scene()
    entries = doc["scene"]["scattering"][0]["entries"]
    entries.pop()
    # These predicates leave entry faces unrestricted. Both runs therefore
    # share the same proposal and seeded photons, making bitwise comparison
    # an oracle for color partitioning rather than for Monte Carlo noise.
    classes = doc["raypath_color"]["classes"]
    classes[0]["match"] = [dict(population=41, symmetry="PBD", **predicate)]
    with simulate(tmp_path, doc) as session:
        xyz, natural, y, *_ = read(*session)
        assert not natural.any() and all(plane.sum() > 0 for plane in y)
    classes.pop(0)
    entries[0]["filter"] = 1
    for i, action in enumerate(("filter_in", "filter_out")):
        doc["filter"] = [dict(id=1, action=action, symmetry="PBD", **predicate)]
        with simulate(tmp_path, doc) as session:
            filtered = read(*session)
            np.testing.assert_array_equal(filtered[0][:, 1], y[i])
            np.testing.assert_array_equal(filtered[2][0], y[i])


def test_globe_back_only(tmp_path):
    doc = scene()
    entries = doc["scene"]["scattering"][0]["entries"]
    entries.pop()
    entries[0]["filter"] = 1
    doc["filter"] = [dict(id=1, action="filter_in", type="raypath", raypath=[3, 5], symmetry="PBD")]
    renderer = doc["render"][0]
    renderer.update(lens=dict(type="globe", fov=30), view=dict(azimuth=0, elevation=20), globe_back_fade=2)
    rules = doc["raypath_color"]["classes"]
    rules.clear()
    with simulate(tmp_path, doc) as session:
        raw, natural, *_ = read(*session)
        assert raw[:, 1].sum() > 0
        np.testing.assert_array_equal(natural, raw)
    rules.extend([dict(created=1, population=41, color=[1, 0, 0]),
                  dict(created=2, population=41, color=[0, 1, 0])])
    with simulate(tmp_path, doc) as session:
        xyz, natural, y, ties, *_ = read(*session)
        np.testing.assert_array_equal(xyz, raw)
        np.testing.assert_array_equal(y[1], raw[:, 1])
        assert not natural.any() and not y[0].any() and ties == [0, 1]
    # Disabling the back contribution must leave no front-side witness.
    renderer["globe_back_fade"] = 0
    with simulate(tmp_path, doc) as session:
        xyz, _, _, ties, *_ = read(*session)
        assert not xyz.any() and ties == [0, 0]


def test_whole_population_specificity(tmp_path):
    doc = scene()
    layers = doc["scene"]["scattering"]
    alternative = layers[0]["entries"].pop()
    layers[0]["prob"] = 0.5
    layers.append(dict(prob=0, entries=[dict(crystal=1, population=43, proportion=100)]))
    rules = [dict(created=9, population=41, color=[1, 0, 0]),
             dict(created=3, population=43, color=[0, 1, 0])]
    doc["raypath_color"]["classes"] = rules
    # Only one way to reach 43, but a path can stop at 41. Use 43 alone
    # as the independent oracle for all second-layer contributions.
    with simulate(tmp_path, doc) as session:
        _, natural, y, ties, *_ = read(*session)
        assert not natural.any() and all(p.any() for p in y) and ties == [0, 0]
    rules[0]["created"] = 2
    with simulate(tmp_path, doc) as session:
        reordered = read(*session)
        np.testing.assert_array_equal(reordered[2], y)
        assert reordered[3] == [0, 0]
    first = rules.pop(0)
    with simulate(tmp_path, doc) as session:
        _, natural, second, *_ = read(*session)
        np.testing.assert_array_equal(natural[:, 1], y[0])
        np.testing.assert_array_equal(second[0], y[1])
    # Even a narrower whole population cannot suppress a custom rule.
    rules.insert(0, dict(created=2, match=[dict(population=41)], color=[1, 0, 0]))
    with simulate(tmp_path, doc) as session:
        xyz, _, custom, ties, *_ = read(*session)
        np.testing.assert_array_equal(custom[0], xyz[:, 1])
        assert not custom[1].any() and ties == [0, 0]
    # With another route into 43 neither whole rule implies the other.
    rules[0] = first
    layers[0]["entries"].append(alternative)
    for created, expected in [(9, [2, 0]), (2, [0, 1])]:
        first["created"] = created
        with simulate(tmp_path, doc) as session:
            assert read(*session)[3] == expected


def test_only_residual_real_ties_are_reported(tmp_path):
    doc = scene()
    entry = dict(population=41, type="entry_exit", entry=3)
    leave = dict(population=41, type="entry_exit", exit=5)
    literal = dict(population=41, type="raypath", raypath=[3, 5])
    rules = [dict(created=9, color=[1, 0, 0], match=[entry]),
             dict(created=20, color=[1, 1, 0], match=[leave]),
             dict(created=2, color=[0, 1, 0], combine="all", match=[entry, leave])]
    doc["raypath_color"]["classes"] = rules
    with simulate(tmp_path, doc) as session:
        full = read(*session)
        assert full[3] == [0, 0, 0] and full[2][2].sum() > 0
    rules[2]["match"] = [literal]
    with simulate(tmp_path, doc) as session:
        partial = read(*session)
        assert partial[3] == [0, 1, 0]
        assert 0 < partial[2][2].sum() < full[2][2].sum()
    rules.reverse()
    with simulate(tmp_path, doc) as session:
        reverse = read(*session)
        assert reverse[3] == [0, 4, 0]
        np.testing.assert_array_equal(reverse[2][::-1], partial[2])
    # Restrict the physical input to the literal. Theoretical overlap still
    # exists but every projected path in it is now claimed by the older rule.
    doc["filter"] = [dict(id=1, type="raypath", raypath=[3, 5], action="filter_in")]
    doc["scene"]["scattering"][0]["entries"][0]["filter"] = 1
    with simulate(tmp_path, doc) as session:
        restricted = read(*session)
        assert restricted[3] == [0, 0, 0]
        assert restricted[2][0].sum() > 0 and not np.any(restricted[2][1:])


def check_device(tmp_path, backend):
    doc = scene()
    doc["scene"]["ray_num"] = 20000
    doc["render"].append(dict(doc["render"][0], id=2, resolution=[64, 32]))
    layers = doc["scene"]["scattering"]
    layers[0]["prob"] = 0.5
    layers.append(dict(prob=0, entries=[dict(crystal=1, population=43, proportion=100)]))
    rules = doc["raypath_color"]["classes"]
    rules.extend([dict(created=4, population=43, color=[0, 1, 0]),
                  dict(created=3, color=[0, 0, 1], combine="all", match=[
                      dict(population=41, type="entry_exit", min_len=2), dict(population=43)])])
    with simulate(tmp_path, doc, backend) as session:
        for index in (0, 1):
            xyz, natural, y, ties, *_ = read(*session, index)
            assert natural.sum() > 0 and all(plane.sum() > 0 for plane in y)
            # The newer L2 paint beats L1 for paths with a one-face L1 segment.
            # A longer L1 path can leave two incomparable custom rules.
            assert ties == [0, 0, 2, 1]
            print(backend, index, xyz[:, 1].sum(), natural[:, 1].sum(), [float(p.sum()) for p in y], ties)


@pytest.mark.parametrize("backend", [api.LUMICE_BACKEND_CPU, pytest.param(
    api.LUMICE_BACKEND_METAL, marks=pytest.mark.skipif(platform.system() != "Darwin", reason="Metal only"))])
def test_multi_scattering(tmp_path, backend):
    check_device(tmp_path, backend)
