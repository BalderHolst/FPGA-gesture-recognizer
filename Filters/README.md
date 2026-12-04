# Filters

This package provides configurable FIR and Butterworth IIR low-pass filters.
Both application functions accept a NumPy array, its sampling rate in hertz,
and a cutoff frequency. The FIR function also requires a tap count; the IIR
function requires an order. They filter along axis 0 by default, so rows are
time samples and columns are independent channels; use `axis` to select
another dimension. The filters are causal and return an array with the same
shape as the input.

Install the package from the project root so it can be imported from other
project directories:

```sh
python -m pip install -e ./Filters
```

Example:

```python
import numpy as np
from Filters import apply_fir_lowpass, apply_iir_lowpass

samples = np.zeros((1040, 3))
fir_filtered = apply_fir_lowpass(
    samples, sampling_rate=104, cutoff_hz=8, num_taps=31
)
iir_filtered = apply_iir_lowpass(
    samples, sampling_rate=104, cutoff_hz=8, order=4
)
```

Use `design_fir_lowpass` and `design_iir_lowpass` to obtain coefficients
without filtering data. Project-specific cutoff, tap-count, and order settings
belong in the calling application rather than this generic package.
