"""CNN architecture shared by gesture model training scripts."""

import tensorflow as tf


def build_gesture_cnn(
    input_shape: tuple[int, int],
    num_classes: int,
) -> tf.keras.Model:
    """Create the 1D CNN used for gesture classification."""
    keras = tf.keras
    model = keras.Sequential(
        [
            keras.layers.Input(shape=input_shape),
            keras.layers.Conv1D(
                8, kernel_size=5, padding="same", use_bias=False, name="conv1"
            ),
            keras.layers.BatchNormalization(epsilon=1e-3, name="bn1"),
            keras.layers.ReLU(),
            keras.layers.MaxPooling1D(pool_size=10),
            keras.layers.Conv1D(
                10, kernel_size=5, padding="same", use_bias=False, name="conv2"
            ),
            keras.layers.BatchNormalization(epsilon=1e-3, name="bn2"),
            keras.layers.ReLU(),
            keras.layers.MaxPooling1D(pool_size=2),
            keras.layers.Conv1D(
                14, kernel_size=3, padding="same", activation="relu", name="conv3"
            ),
            keras.layers.GlobalAveragePooling1D(),
            keras.layers.Dropout(0.25),
            keras.layers.Dense(num_classes, name="classifier"),
        ],
        name="gesture_cnn_1d",
    )
    model.compile(
        optimizer=keras.optimizers.Adam(learning_rate=1e-3),
        loss=keras.losses.SparseCategoricalCrossentropy(from_logits=True),
        metrics=[keras.metrics.SparseCategoricalAccuracy(name="accuracy")],
    )
    return model
