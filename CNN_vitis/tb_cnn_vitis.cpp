#include "cnn_vitis.h"
#include "gesture_cnn_1d_normalization.h"

#include <algorithm>
#include <array>
#include <cerrno>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <dirent.h>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

#ifndef CNN_TEST_DATA_ROOT
#define CNN_TEST_DATA_ROOT "/media/balder/9e0a65ed-b1cb-4af3-bb80-32b86e058df4/balder/projects/FPGA-gesture-recognizer/Data_augment/data_split/test"
#endif

namespace {

using Sample = std::array<float, CNN_INPUT_CHANNELS>;

std::string trim(const std::string& value) {
    const std::string whitespace = " \t\r\n";
    const std::size_t first = value.find_first_not_of(whitespace);
    if (first == std::string::npos) {
        return "";
    }
    const std::size_t last = value.find_last_not_of(whitespace);
    return value.substr(first, last - first + 1);
}

std::vector<std::string> split_csv_line(const std::string& line) {
    std::vector<std::string> fields;
    std::stringstream stream(line);
    std::string field;
    while (std::getline(stream, field, ',')) {
        fields.push_back(trim(field));
    }
    return fields;
}

bool read_recording(
    const std::string& path,
    std::vector<Sample>& samples,
    std::string& error
) {
    std::ifstream file(path.c_str());
    if (!file) {
        error = "cannot open " + path;
        return false;
    }

    std::string line;
    if (!std::getline(file, line)) {
        error = "missing CSV header in " + path;
        return false;
    }
    const std::vector<std::string> header = split_csv_line(line);
    int channel_columns[CNN_INPUT_CHANNELS];
    for (int channel = 0; channel < CNN_INPUT_CHANNELS; ++channel) {
        channel_columns[channel] = -1;
        for (std::size_t column = 0; column < header.size(); ++column) {
            if (header[column] == cnn_channel_names[channel]) {
                channel_columns[channel] = static_cast<int>(column);
                break;
            }
        }
        if (channel_columns[channel] < 0) {
            error = "missing channel " + std::string(cnn_channel_names[channel]) +
                    " in " + path;
            return false;
        }
    }

    std::size_t line_number = 1;
    while (std::getline(file, line)) {
        ++line_number;
        if (trim(line).empty()) {
            continue;
        }
        const std::vector<std::string> fields = split_csv_line(line);
        Sample sample;
        for (int channel = 0; channel < CNN_INPUT_CHANNELS; ++channel) {
            const int column = channel_columns[channel];
            if (static_cast<std::size_t>(column) >= fields.size()) {
                error = "too few columns at " + path + ":" +
                        std::to_string(line_number);
                return false;
            }
            const char* text = fields[column].c_str();
            char* end = nullptr;
            errno = 0;
            const float value = std::strtof(text, &end);
            if (end == text || *end != '\0' || errno == ERANGE ||
                !std::isfinite(value)) {
                error = "invalid numeric sample at " + path + ":" +
                        std::to_string(line_number);
                return false;
            }
            sample[channel] = value;
        }
        samples.push_back(sample);
    }

    if (samples.empty()) {
        error = "no samples in " + path;
        return false;
    }
    return true;
}

// NOTE: The accuracy printed by this testbench does not match the software or
// board accuracy, so do not report it. It uses the recordings in data_split/test,
// but prepares them differently from train_CNN/train_CNNs.ipynb:
//   - The recordings are not filtered, not even for the FIR and IIR networks.
//   - Repeated sensor reads are not removed.
//   - The window covers the most movement over all channels. The notebook
//     centers it on the gyroscope activity.
// For comparable results, use the windows the notebook exports to
// train_CNN/test_signals.
void prepare_input(const std::vector<Sample>& samples, cnn_data_t input[]) {
    const std::size_t target_length = CNN_INPUT_SAMPLES;
    std::size_t start = 0;

    if (samples.size() > target_length) {
        const std::size_t window_width = target_length - 1;
        std::vector<double> movement(samples.size() - 1, 0.0);
        for (std::size_t index = 0; index + 1 < samples.size(); ++index) {
            for (int channel = 0; channel < CNN_INPUT_CHANNELS; ++channel) {
                movement[index] += std::fabs(
                    static_cast<double>(samples[index + 1][channel]) -
                    samples[index][channel]
                );
            }
        }

        double activity = 0.0;
        for (std::size_t index = 0; index < window_width; ++index) {
            activity += movement[index];
        }
        double best_activity = activity;
        for (std::size_t candidate = 1;
             candidate + target_length <= samples.size();
             ++candidate) {
            activity += movement[candidate + window_width - 1] -
                        movement[candidate - 1];
            if (activity > best_activity) {
                best_activity = activity;
                start = candidate;
            }
        }
    }

    const std::size_t padding =
        samples.size() < target_length ? target_length - samples.size() : 0;
    for (std::size_t sample_index = 0;
         sample_index < target_length;
         ++sample_index) {
        const std::size_t source_index =
            sample_index < padding ? 0 : start + sample_index - padding;
        for (int channel = 0; channel < CNN_INPUT_CHANNELS; ++channel) {
            const float raw = samples[source_index][channel];
            input[sample_index * CNN_INPUT_CHANNELS + channel] =
                cnn_data_t(
                    (raw - cnn_normalization_mean[channel]) /
                    cnn_normalization_std[channel]
                );
        }
    }
}

bool is_csv_file(const std::string& name) {
    const std::string suffix = ".csv";
    return name.size() >= suffix.size() &&
           name.compare(name.size() - suffix.size(), suffix.size(), suffix) == 0;
}

}  // namespace

int main(int argc, char** argv) {
    const std::string test_root =
        argc > 1 ? argv[1] : CNN_TEST_DATA_ROOT;
    if (test_root.empty() || test_root[0] != '/') {
        std::cerr << "Test data path must be absolute: " << test_root << '\n';
        return 2;
    }

    int confusion[CNN_CLASS_COUNT][CNN_CLASS_COUNT] = {};
    int total = 0;
    int correct = 0;

    for (int expected = 0; expected < CNN_CLASS_COUNT; ++expected) {
        const std::string class_directory =
            test_root + "/" + cnn_gesture_names[expected];
        DIR* directory = opendir(class_directory.c_str());
        if (directory == nullptr) {
            std::perror(class_directory.c_str());
            return 2;
        }

        std::vector<std::string> paths;
        struct dirent* entry = nullptr;
        while ((entry = readdir(directory)) != nullptr) {
            const std::string name(entry->d_name);
            if (is_csv_file(name)) {
                paths.push_back(class_directory + "/" + name);
            }
        }
        closedir(directory);
        std::sort(paths.begin(), paths.end());
        if (paths.empty()) {
            std::cerr << "No CSV test recordings in " << class_directory << '\n';
            return 2;
        }

        for (std::size_t file_index = 0; file_index < paths.size(); ++file_index) {
            std::vector<Sample> samples;
            std::string error;
            if (!read_recording(paths[file_index], samples, error)) {
                std::cerr << error << '\n';
                return 2;
            }

            cnn_data_t input[CNN_INPUT_SAMPLES * CNN_INPUT_CHANNELS];
            cnn_data_t logits[CNN_CLASS_COUNT];
            prepare_input(samples, input);
            const int predicted = hls_network(input, logits);
            if (predicted < 0 || predicted >= CNN_CLASS_COUNT) {
                std::cerr << "Invalid class index " << predicted
                          << " returned for " << paths[file_index] << '\n';
                return 2;
            }
            ++confusion[expected][predicted];
            ++total;
            if (predicted == expected) {
                ++correct;
            } else {
                std::cout << "Mismatch: " << paths[file_index]
                          << " expected=" << cnn_gesture_names[expected]
                          << " predicted=" << cnn_gesture_names[predicted]
                          << '\n';
            }
        }
    }

    std::cout << "Accuracy: " << correct << "/" << total;
    if (total > 0) {
        std::cout << " (" << (100.0 * correct / total) << "%)";
    }
    std::cout << "\nConfusion matrix (rows=true, columns=predicted):\n";
    for (int row = 0; row < CNN_CLASS_COUNT; ++row) {
        for (int column = 0; column < CNN_CLASS_COUNT; ++column) {
            std::cout << confusion[row][column]
                      << (column + 1 == CNN_CLASS_COUNT ? '\n' : ' ');
        }
    }

    return 0;
}
