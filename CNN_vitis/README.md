# CNN Vitis HLS

`hls_network` implements inference for the trained 1D CNN using the network arrays in `train_CNN/hls_export/gesture_cnn_1d_network.h`.

## Interface

- `input`: row-major normalized sensor samples, `[sample][channel]`, in the exported channel order.
- `logits`: receives the five unnormalized class scores.
- Return value: index of the greatest logit.

The application code must normalize raw sensor samples before calling HLS. Include `gesture_cnn_1d_normalization.h` to access the per-channel means, standard deviations, channel names, and gesture labels. The HLS top receives normalized values. Dropout is omitted because it is inactive during inference.

## Network details

The implementation follows the network's Conv1D → batch normalization → ReLU → max-pooling stages, followed by global average pooling and the dense classifier. Convolution kernel sizes and channel counts, pooling sizes, and batch-normalization epsilon come from the network header.

Batch normalization uses Keras' inference formula. The classifier returns logits; it does not calculate softmax.

Add `cnn_vitis.cpp` as the Vitis HLS top source and select `hls_network` as the top function. Set include paths for `CNN_vitis/` and `train_CNN/hls_export/`; source files use header names without relative paths.

## C simulation testbench

Add `tb_cnn_vitis.cpp` as the C-simulation testbench alongside `cnn_vitis.cpp`. It loads the test recordings from an absolute data-root path, applies the same most-active-window selection, first-sample padding, and normalization as the training notebook, then reports accuracy and a confusion matrix.

The default test-data root is embedded in the testbench. To use another location, pass an absolute path as the testbench argument or change `CNN_TEST_DATA_ROOT`. File and data errors return a nonzero status; expected model misclassifications are reported but do not fail C simulation.
