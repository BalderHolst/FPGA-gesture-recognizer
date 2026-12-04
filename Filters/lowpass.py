"""FIR and IIR low-pass filter design and application."""

import math
from numbers import Integral, Real

import numpy as np
from scipy import signal


def _validate_sampling_rate(sampling_rate: Real) -> float:
    if isinstance(sampling_rate, bool) or not isinstance(sampling_rate, Real):
        raise TypeError("sampling_rate must be a real number")
    sampling_rate = float(sampling_rate)
    if not math.isfinite(sampling_rate) or sampling_rate <= 0:
        raise ValueError("sampling_rate must be finite and greater than 0 Hz")
    return sampling_rate


def _validate_cutoff(cutoff_hz: Real, sampling_rate: float) -> float:
    if isinstance(cutoff_hz, bool) or not isinstance(cutoff_hz, Real):
        raise TypeError("cutoff_hz must be a real number")
    cutoff_hz = float(cutoff_hz)
    if not math.isfinite(cutoff_hz) or cutoff_hz <= 0:
        raise ValueError("cutoff_hz must be finite and greater than 0 Hz")
    if cutoff_hz >= sampling_rate / 2:
        raise ValueError("cutoff_hz must be below the Nyquist frequency")
    return cutoff_hz


def _validate_order(order: int, name: str) -> int:
    if isinstance(order, bool) or not isinstance(order, Integral):
        raise TypeError(f"{name} must be an integer")
    if order < 1:
        raise ValueError(f"{name} must be at least 1")
    return int(order)


def _prepare_data(data: np.ndarray, axis: int) -> tuple[np.ndarray, int]:
    values = np.asarray(data)
    if values.ndim == 0:
        raise ValueError("data must have at least one dimension")
    if not np.issubdtype(values.dtype, np.number) or np.iscomplexobj(values):
        raise TypeError("data must contain real numeric values")
    if values.size == 0:
        raise ValueError("data must not be empty")
    if isinstance(axis, bool) or not isinstance(axis, Integral):
        raise TypeError("axis must be an integer")

    axis = int(axis)
    if axis < -values.ndim or axis >= values.ndim:
        raise ValueError(
            f"axis {axis} is out of bounds for array with {values.ndim} dimensions"
        )
    return np.asarray(values, dtype=np.float64), axis % values.ndim


def design_fir_lowpass(
    sampling_rate: Real,
    cutoff_hz: Real,
    num_taps: int,
) -> np.ndarray:
    """Return FIR low-pass coefficients for ``cutoff_hz``."""
    sampling_rate = _validate_sampling_rate(sampling_rate)
    cutoff_hz = _validate_cutoff(cutoff_hz, sampling_rate)
    num_taps = _validate_order(num_taps, "num_taps")
    if num_taps < 3:
        raise ValueError("num_taps must be at least 3")
    return signal.firwin(num_taps, cutoff_hz, fs=sampling_rate)


def design_iir_lowpass(
    sampling_rate: Real,
    cutoff_hz: Real,
    order: int,
) -> np.ndarray:
    """Return Butterworth low-pass coefficients for ``cutoff_hz``."""
    sampling_rate = _validate_sampling_rate(sampling_rate)
    cutoff_hz = _validate_cutoff(cutoff_hz, sampling_rate)
    order = _validate_order(order, "order")
    return signal.butter(
        order,
        cutoff_hz,
        btype="lowpass",
        fs=sampling_rate,
        output="sos",
    )


def apply_fir_lowpass(
    data: np.ndarray,
    sampling_rate: Real,
    *,
    cutoff_hz: Real,
    num_taps: int,
    axis: int = 0,
) -> np.ndarray:
    """Apply a causal FIR low-pass filter along ``axis``.

    The default axis is 0, treating rows as time samples and columns as
    independent channels.
    """
    values, axis = _prepare_data(data, axis)
    coefficients = design_fir_lowpass(sampling_rate, cutoff_hz, num_taps)
    return signal.lfilter(coefficients, [1.0], values, axis=axis)


def apply_iir_lowpass(
    data: np.ndarray,
    sampling_rate: Real,
    *,
    cutoff_hz: Real,
    order: int,
    axis: int = 0,
) -> np.ndarray:
    """Apply a causal Butterworth IIR low-pass filter along ``axis``.

    The default axis is 0, treating rows as time samples and columns as
    independent channels.
    """
    values, axis = _prepare_data(data, axis)
    coefficients = design_iir_lowpass(sampling_rate, cutoff_hz, order)
    return signal.sosfilt(coefficients, values, axis=axis)
