"""Small lamp scenes shared by CLI smoke and backend statistical parity."""

import copy
import json

from test.e2e.runner import get_project_root


def lamp_scene(case="wide", ray_num=400000):
    doc = json.loads((get_project_root() / "test/e2e/configs/cpu_backend_route.json").read_text())
    doc["render"][0]["resolution"] = [128, 64]
    doc["scene"]["ray_num"] = ray_num
    doc["scene"]["max_hits"] = 5
    doc["scene"]["light_source"] = {
        "type": "lamp", "altitude": 25.0, "azimuth": 17.0,
        "distance": 10.0, "radius": 0.0, "range": 0.0, "extinction": 0.0,
        "spectrum": [{"wavelength": 555, "weight": 1.0}],
    }
    axis = doc["crystal"][0]["axis"]
    light = doc["scene"]["light_source"]
    if case == "wide_smooth":
        axis["zenith"] = {"type": "gauss", "mean": 70.0, "std": 45.0}
        axis["roll"] = {"type": "laplacian", "mean": 20.0, "std": 60.0}
    elif case in ("plate", "sphere", "smooth_azimuth"):
        axis["zenith"] = {"type": "gauss", "mean": 0.0, "std": 6.0}
        doc["crystal"][0]["shape"]["height"] = 0.2
        if case == "sphere":
            light["radius"] = 0.5
        if case == "smooth_azimuth":
            axis["azimuth"] = {"type": "gauss", "mean": 25.0, "std": 65.0}
    elif case == "column":
        axis["zenith"] = {"type": "gauss", "mean": 90.0, "std": 6.0}
        doc["crystal"][0]["shape"]["height"] = 2.0
    elif case == "overhead":
        light["altitude"] = 90.0
    elif case == "clipped":
        light.update(range=18.0, z_min=0.5, z_max=9.0, extinction=0.03,
                     beam={"half_angle": 75.0, "tilt": 30.0, "azimuth": 15.0})
    elif case == "adaptive":
        other = copy.deepcopy(doc["crystal"][0])
        other["id"] = 2
        other["shape"]["height"] = 0.3
        doc["crystal"].append(other)
        doc["scene"]["scattering"][0]["entries"] = [
            {"crystal": 1, "proportion": 80.0}, {"crystal": 2, "proportion": 20.0},
        ]
        doc["scene"]["ray_allocation"] = "adaptive"
    elif case != "wide":
        raise ValueError(case)
    return doc
