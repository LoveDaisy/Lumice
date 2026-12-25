"""Thin NumPy/ctypes access to test-only MC verification primitives.

Pass an existing liblumice_testapi CDLL to share an engine with a test runner.
Offline tools can pass its path; this module installs no logging callbacks.
"""

import ctypes as ct

import numpy as np


class VerificationApi:
    def __init__(self, library):
        self.lib = ct.CDLL(str(library)) if not isinstance(library, ct.CDLL) else library
        self.lib.LUMICE_TEST_DisplayXyzToSrgb.argtypes = [ct.c_void_p, ct.c_void_p, ct.c_int, ct.c_float]
        self.lib.LUMICE_TEST_GetAnchorLayout.argtypes = [ct.POINTER(ct.c_int)] * 2
        self.lib.LUMICE_TEST_AnchorL99Sky.argtypes = [ct.c_void_p, ct.c_int, ct.c_int, ct.POINTER(ct.c_float)]
        self.lib.LUMICE_TEST_Prism35Ranges.argtypes = [
            ct.c_float, ct.c_float, ct.c_uint, ct.c_int, *([ct.c_void_p] * 4)]
        for name in ("DisplayXyzToSrgb", "GetAnchorLayout", "AnchorL99Sky", "Prism35Ranges"):
            getattr(self.lib, "LUMICE_TEST_" + name).restype = ct.c_int

    @staticmethod
    def _check(error):
        if error:
            raise ValueError(f"verification API returned LUMICE_ErrorCode {error}")

    def display(self, xyz, gain=1.0):
        """Natural-color screen RGB8, without overlays, background or visibility clipping."""
        xyz = np.ascontiguousarray(xyz, dtype=np.float32)
        if xyz.ndim < 1 or xyz.shape[-1] != 3 or not np.isfinite(xyz).all():
            raise ValueError("finite XYZ array with final dimension 3 required")
        count = xyz.size // 3
        if count > np.iinfo(np.int32).max // 3:
            raise ValueError("too many pixels")
        rgb = np.empty(xyz.shape, dtype=np.uint8)
        self._check(self.lib.LUMICE_TEST_DisplayXyzToSrgb(xyz.ctypes.data, rgb.ctypes.data, count, gain))
        return rgb

    @property
    def anchor_shape(self):
        width, height = ct.c_int(), ct.c_int()
        self._check(self.lib.LUMICE_TEST_GetAnchorLayout(ct.byref(width), ct.byref(height)))
        return height.value, width.value

    def anchor(self, plane):
        """Full-sky L99 radiance of accumulated double Y, before emission normalization."""
        plane = np.ascontiguousarray(plane, dtype=np.float64)
        if plane.shape != self.anchor_shape or not np.isfinite(plane).all() or np.any(plane < 0):
            raise ValueError(f"finite nonnegative Y plane of shape {self.anchor_shape} required")
        value = ct.c_float()
        self._check(self.lib.LUMICE_TEST_AnchorL99Sky(
            plane.ctypes.data, plane.shape[1], plane.shape[0], ct.byref(value)))
        return value.value

    def prism35_ranges(self, index, height, z, t, y, seed=17):
        """Rows [tlo,thi,ylo,yhi,hlo,hhi,draw_h,1/pdf]; h points along axial travel."""
        arrays = [np.ascontiguousarray(v, dtype=np.float32) for v in (z, t, y)]
        if any(v.ndim != 1 or v.shape != arrays[0].shape or not np.isfinite(v).all() for v in arrays):
            raise ValueError("equal-length finite one-dimensional z,t,y arrays required")
        index = np.float32(index)
        if np.any(arrays[0].astype(float)**2 + arrays[1].astype(float)**2 >= float(index)**2):
            raise ValueError("z*z+t*t must be less than index squared after float32 conversion")
        if not 0 <= seed <= 0xffffffff or len(arrays[0]) > np.iinfo(np.int32).max:
            raise ValueError("seed/count out of range")
        out = np.empty((len(arrays[0]), 8), dtype=np.float32)
        self._check(self.lib.LUMICE_TEST_Prism35Ranges(
            index, height, seed, len(out), *[v.ctypes.data for v in arrays], out.ctypes.data))
        return out.astype(np.float64)
