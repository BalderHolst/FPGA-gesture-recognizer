"""Low-pass filters for NumPy sensor data."""

from .lowpass import (
    apply_fir_lowpass,
    apply_iir_lowpass,
    design_fir_lowpass,
    design_iir_lowpass,
)

__all__ = [
    "apply_fir_lowpass",
    "apply_iir_lowpass",
    "design_fir_lowpass",
    "design_iir_lowpass",
]
