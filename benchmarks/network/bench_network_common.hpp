//
// Copyright 2024-2026 Nadeem Ahmed
//
// SPDX-License-Identifier: Apache-2.0
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.
//
// For research citation guidance, see RESEARCH-CITATION.md.
//

//
// Common Network Benchmark Utilities for NoisePQC++
//

#ifndef NOISEPQC_BENCH_NETWORK_COMMON_HPP
#define NOISEPQC_BENCH_NETWORK_COMMON_HPP

#include <asio.hpp>
import std;
import noise;

namespace NoiseBench::Network {

using asio::ip::tcp;
using namespace Noise;

// ============================================================================
// Constants
// ============================================================================

constexpr std::uint16_t DEFAULT_PORT = 12346;
constexpr std::size_t MAX_MESSAGE_SIZE = 65535;

// ============================================================================
// Mode Configuration
// ============================================================================

struct ModeConfig {
    std::string mode;           // "xx", "pqxx", "xxhfs" etc.
    std::string protocol_str;   // Full protocol string
    std::string description;    // Human-readable description
    std::size_t expected_messages; // Number of handshake messages
};

inline ModeConfig get_mode_config(std::string_view mode) {
    // Classical patterns
    if (mode == "nn") {
        return {"nn", "Noise_NN_25519_ChaChaPoly_BLAKE2s",
                "Classical NN (X25519)", 2};
    }
    if (mode == "xx") {
        return {"xx", "Noise_XX_25519_ChaChaPoly_BLAKE2s",
                "Classical XX (X25519)", 3};
    }
    if (mode == "ik") {
        return {"ik", "Noise_IK_25519_ChaChaPoly_BLAKE2s",
                "Classical IK (X25519)", 2};
    }
    if (mode == "kk") {
        return {"kk", "Noise_KK_25519_ChaChaPoly_BLAKE2s",
                "Classical KK (X25519)", 2};
    }

    // Post-Quantum patterns
    if (mode == "pqnn") {
        return {"pqnn", "Noise_pqNN_M768_ChaChaPoly_BLAKE2s",
                "Post-Quantum pqNN (ML-KEM-768)", 2};
    }
    if (mode == "pqxx") {
        return {"pqxx", "Noise_pqXX_M768_ChaChaPoly_BLAKE2s",
                "Post-Quantum pqXX (ML-KEM-768)", 4};
    }
    if (mode == "pqik") {
        return {"pqik", "Noise_pqIK_M768_ChaChaPoly_BLAKE2s",
                "Post-Quantum pqIK (ML-KEM-768)", 2};
    }
    if (mode == "pqkk") {
        return {"pqkk", "Noise_pqKK_M768_ChaChaPoly_BLAKE2s",
                "Post-Quantum pqKK (ML-KEM-768)", 2};
    }

    // HFS (Hybrid Forward Secrecy) patterns
    if (mode == "nnhfs") {
        return {"nnhfs", "Noise_NNhfs_25519+M768_ChaChaPoly_BLAKE2s",
                "Hybrid NNhfs (X25519+ML-KEM-768)", 2};
    }
    if (mode == "xxhfs") {
        return {"xxhfs", "Noise_XXhfs_25519+M768_ChaChaPoly_BLAKE2s",
                "Hybrid XXhfs (X25519+ML-KEM-768)", 3};
    }
    if (mode == "ikhfs") {
        return {"ikhfs", "Noise_IKhfs_25519+M768_ChaChaPoly_BLAKE2s",
                "Hybrid IKhfs (X25519+ML-KEM-768)", 2};
    }
    if (mode == "kkhfs") {
        return {"kkhfs", "Noise_KKhfs_25519+M768_ChaChaPoly_BLAKE2s",
                "Hybrid KKhfs (X25519+ML-KEM-768)", 2};
    }

    throw std::invalid_argument(std::format("Unknown mode: '{}'", mode));
}

// Check if pattern requires static keys
inline bool pattern_needs_static(std::string_view mode) {
    return mode != "nn" && mode != "pqnn" && mode != "nnhfs";
}

// Check if initiator needs remote static (IK, KK patterns)
inline bool initiator_needs_remote_static(std::string_view mode) {
    return mode == "ik" || mode == "kk" ||
           mode == "pqik" || mode == "pqkk" ||
           mode == "ikhfs" || mode == "kkhfs";
}

// Check if responder needs remote static (KK patterns only)
inline bool responder_needs_remote_static(std::string_view mode) {
    return mode == "kk" || mode == "pqkk" || mode == "kkhfs";
}

// ============================================================================
// Static Key Files (ik and kk modes)
// ============================================================================
//
// The ik and kk patterns use static keys that are known before the handshake. The
// benchmark tools take them from key files made beforehand (bench_server --keygen <dir>),
// so no key travels on the benchmark connection.
//
// A key file is plain text with LF line ends:
//   line 1   # NoisePQC++ network benchmark key, mode <mode>, algorithm <name>. For benchmarks only.
//   .pub     one more line: the public key in lowercase hex
//   .key     two more lines: "private: <hex>" and "public: <hex>"

constexpr std::string_view KEY_FILE_HEADER_PREFIX = "# NoisePQC++ network benchmark key, mode ";
constexpr std::string_view KEY_FILE_PRIVATE_LABEL = "private: ";
constexpr std::string_view KEY_FILE_PUBLIC_LABEL = "public: ";

// This side's key pair and the peer's public key, as loaded from key files. A member is
// empty when its option was not given or the mode does not use it.
struct StaticKeys {
    KeyPair local;
    PublicKey remote;
};

inline std::string key_file_header(std::string_view mode, std::string_view algorithm) {
    return std::format("{}{}, algorithm {}. For benchmarks only.", KEY_FILE_HEADER_PREFIX, mode, algorithm);
}

// Raw private key size of the mode's first algorithm: the scalar for X25519 and X448, the
// 64-byte seed (d || z, FIPS 203) for every ML-KEM parameter set.
inline std::size_t private_key_size(const Dh& dh) {
    constexpr std::size_t ML_KEM_SEED_SIZE = 64;
    return dh.IsKEM() ? ML_KEM_SEED_SIZE : static_cast<std::size_t>(dh.Size());
}

inline std::string to_hex(std::span<const std::uint8_t> bytes) {
    constexpr std::string_view digits = "0123456789abcdef";
    std::string hex;
    hex.reserve(bytes.size() * 2);
    for (const auto byte : bytes) {
        hex.push_back(digits[byte >> 4]);
        hex.push_back(digits[byte & 0x0F]);
    }
    return hex;
}

// Lowercase hex only, as the tools write it. Returns nothing for any other text.
inline std::optional<std::vector<std::uint8_t>> from_hex(std::string_view hex) {
    const auto nibble = [](const char c) -> std::optional<std::uint8_t> {
        if (c >= '0' && c <= '9') return static_cast<std::uint8_t>(c - '0');
        if (c >= 'a' && c <= 'f') return static_cast<std::uint8_t>(c - 'a' + 10);
        return std::nullopt;
    };

    if (hex.empty() || hex.size() % 2 != 0) {
        return std::nullopt;
    }

    std::vector<std::uint8_t> bytes;
    bytes.reserve(hex.size() / 2);
    for (std::size_t i = 0; i < hex.size(); i += 2) {
        const auto high = nibble(hex[i]);
        const auto low = nibble(hex[i + 1]);
        if (!high || !low) {
            return std::nullopt;
        }
        bytes.push_back(static_cast<std::uint8_t>((*high << 4) | *low));
    }
    return bytes;
}

// Creates one key file. An existing file is never replaced. On POSIX a secret file is
// owner-only (0600) before any key byte is written to it.
inline void write_key_file(const std::filesystem::path& path, std::string_view text,
                           [[maybe_unused]] bool secret) {
    std::ofstream file(path, std::ios::out | std::ios::binary | std::ios::noreplace);
    if (!file.is_open()) {
        throw NoiseError(std::format("Cannot create key file '{}'", path.string()));
    }
#ifndef _WIN32
    if (secret) {
        std::filesystem::permissions(path,
            std::filesystem::perms::owner_read | std::filesystem::perms::owner_write,
            std::filesystem::perm_options::replace);
    }
#endif
    file << text;
    file.close();
    if (file.fail()) {
        throw NoiseError(std::format("Cannot write key file '{}'", path.string()));
    }
}

// bench_server --keygen: writes server.key, server.pub, client.key and client.pub for the
// mode into dir (created if needed). The keys are of the mode's first algorithm.
inline void generate_key_files(const ModeConfig& config, const std::filesystem::path& dir) {
    constexpr std::array<std::string_view, 2> sides{"server", "client"};

    const Protocol protocol(config.protocol_str);
    const std::string header = key_file_header(config.mode, protocol.dh.String());

    std::filesystem::create_directories(dir);
    for (const auto side : sides) {
        for (const auto extension : {".key", ".pub"}) {
            const auto path = dir / std::format("{}{}", side, extension);
            if (std::filesystem::exists(path)) {
                throw NoiseError(std::format("Key file '{}' exists already; it is not overwritten", path.string()));
            }
        }
    }

    for (const auto side : sides) {
        const KeyPair keys = protocol.dh.GenerateKeypair();
        const std::string public_hex = to_hex(keys.public_key);
        write_key_file(dir / std::format("{}.key", side),
                       std::format("{}\n{}{}\n{}{}\n", header,
                                   KEY_FILE_PRIVATE_LABEL, to_hex(keys.private_key),
                                   KEY_FILE_PUBLIC_LABEL, public_hex),
                       true);
        write_key_file(dir / std::format("{}.pub", side),
                       std::format("{}\n{}\n", header, public_hex),
                       false);
    }
}

// Reads a key file's lines after the header, which must be the header of this mode.
inline std::vector<std::string> read_key_file(const std::string& filename, const ModeConfig& config,
                                              const Dh& dh, std::size_t expected_lines) {
    std::ifstream file(filename, std::ios::in | std::ios::binary);
    if (!file.is_open()) {
        throw NoiseError(std::format("Cannot open key file '{}'", filename));
    }

    std::vector<std::string> lines;
    for (std::string line; std::getline(file, line);) {
        lines.push_back(std::move(line));
    }

    if (lines.empty() || !lines.front().starts_with(KEY_FILE_HEADER_PREFIX)) {
        throw NoiseError(std::format("'{}' is not a network benchmark key file", filename));
    }
    if (lines.front() != key_file_header(config.mode, dh.String())) {
        const std::string_view rest = std::string_view{lines.front()}.substr(KEY_FILE_HEADER_PREFIX.size());
        const std::string_view file_mode = rest.substr(0, rest.find(','));
        if (file_mode == config.mode) {
            throw NoiseError(std::format("Key file '{}' has a damaged header line", filename));
        }
        throw NoiseError(std::format("Key file '{}' is for mode '{}', not for mode '{}'",
                                     filename, file_mode, config.mode));
    }
    if (lines.size() != expected_lines + 1) {
        throw NoiseError(std::format("Key file '{}' has {} lines after the header, expected {}",
                                     filename, lines.size() - 1, expected_lines));
    }

    lines.erase(lines.begin());
    return lines;
}

// Decodes one key line ("<label><hex>") and checks the key's length.
inline std::vector<std::uint8_t> decode_key_line(std::string_view line, std::string_view label,
                                                 std::size_t expected_size, std::string_view what,
                                                 const std::string& filename, const ModeConfig& config) {
    if (!line.starts_with(label)) {
        throw NoiseError(std::format("Key file '{}': the {} key line is missing", filename, what));
    }
    auto key = from_hex(line.substr(label.size()));
    if (!key) {
        throw NoiseError(std::format("Key file '{}': the {} key is not lowercase hex", filename, what));
    }
    if (key->size() != expected_size) {
        throw NoiseError(std::format("Key file '{}': the {} key has {} bytes, mode '{}' needs {}",
                                     filename, what, key->size(), config.mode, expected_size));
    }
    return std::move(*key);
}

// --static-key: a .key file (this side's key pair).
inline KeyPair load_key_pair(const std::string& filename, const ModeConfig& config, const Dh& dh) {
    const auto lines = read_key_file(filename, config, dh, 2);
    return KeyPair{
        .private_key = decode_key_line(lines[0], KEY_FILE_PRIVATE_LABEL, private_key_size(dh),
                                       "private", filename, config),
        .public_key = decode_key_line(lines[1], KEY_FILE_PUBLIC_LABEL, dh.PublicKeySize(),
                                      "public", filename, config)
    };
}

// --remote-static: a .pub file (the peer's public key).
inline PublicKey load_public_key(const std::string& filename, const ModeConfig& config, const Dh& dh) {
    const auto lines = read_key_file(filename, config, dh, 1);
    return decode_key_line(lines[0], "", dh.PublicKeySize(), "public", filename, config);
}

// Applies the rules of --static-key and --remote-static for one side and loads the files.
//
//   --static-key     required: server in the ik and kk modes, client in the kk modes
//                    used:     every mode with a static key (all but nn, pqnn, nnhfs)
//   --remote-static  required and used: client in the ik and kk modes, server in the kk modes
//
// A required option that is missing is an error. An option the mode does not use is
// ignored with one warning line, and its file is not read.
inline StaticKeys load_static_keys(const ModeConfig& config, bool is_initiator,
                                   const std::string& static_key_file,
                                   const std::string& remote_static_file) {
    const std::string_view mode = config.mode;
    const bool local_required = is_initiator ? responder_needs_remote_static(mode)
                                             : initiator_needs_remote_static(mode);
    const bool local_used = pattern_needs_static(mode);
    const bool remote_used = is_initiator ? initiator_needs_remote_static(mode)
                                          : responder_needs_remote_static(mode);

    if (local_required && static_key_file.empty()) {
        throw NoiseError(std::format(
            "Mode '{}' requires --static-key <file> ({}, made by bench_server --mode {} --keygen <dir>)",
            mode, is_initiator ? "client.key" : "server.key", mode));
    }
    if (remote_used && remote_static_file.empty()) {
        throw NoiseError(std::format(
            "Mode '{}' requires --remote-static <file> ({}, made by bench_server --mode {} --keygen <dir>)",
            mode, is_initiator ? "server.pub" : "client.pub", mode));
    }

    const bool local_ignored = !local_used && !static_key_file.empty();
    const bool remote_ignored = !remote_used && !remote_static_file.empty();
    if (local_ignored || remote_ignored) {
        std::println(stderr, "Warning: mode '{}' does not use {} here; ignored", mode,
                     local_ignored && remote_ignored ? "--static-key and --remote-static"
                     : local_ignored ? "--static-key" : "--remote-static");
    }

    const Protocol protocol(config.protocol_str);
    StaticKeys keys;
    if (local_used && !static_key_file.empty()) {
        keys.local = load_key_pair(static_key_file, config, protocol.dh);
    }
    if (remote_used) {
        keys.remote = load_public_key(remote_static_file, config, protocol.dh);
    }
    return keys;
}

// ============================================================================
// Timing Metrics
// ============================================================================

struct HandshakeTiming {
    std::chrono::nanoseconds total_rtt{0};
    std::chrono::nanoseconds connect_time{0};
    std::size_t bytes_sent{0};
    std::size_t bytes_received{0};
    std::uint32_t message_count{0};
    bool success{false};
};

// ============================================================================
// Message Framing (same format as examples/asio-networking/asio_common.hpp)
// ============================================================================

inline void send_framed(tcp::socket& socket, std::span<const std::uint8_t> data) {
    if (data.size() > MAX_MESSAGE_SIZE) {
        throw NoiseError("Message exceeds maximum size");
    }

    std::uint32_t length = static_cast<std::uint32_t>(data.size());
    std::array<std::uint8_t, 4> header{
        static_cast<std::uint8_t>((length >> 24) & 0xFF),
        static_cast<std::uint8_t>((length >> 16) & 0xFF),
        static_cast<std::uint8_t>((length >> 8) & 0xFF),
        static_cast<std::uint8_t>(length & 0xFF)
    };

    asio::write(socket, asio::buffer(header));
    if (!data.empty()) {
        asio::write(socket, asio::buffer(data.data(), data.size()));
    }
}

inline std::vector<std::uint8_t> recv_framed(tcp::socket& socket) {
    std::array<std::uint8_t, 4> header{};
    asio::read(socket, asio::buffer(header));

    std::uint32_t length =
        (static_cast<std::uint32_t>(header[0]) << 24) |
        (static_cast<std::uint32_t>(header[1]) << 16) |
        (static_cast<std::uint32_t>(header[2]) << 8) |
        static_cast<std::uint32_t>(header[3]);

    if (length > MAX_MESSAGE_SIZE) {
        throw NoiseError("Received message exceeds maximum size");
    }

    std::vector<std::uint8_t> data(length);
    if (length > 0) {
        asio::read(socket, asio::buffer(data));
    }
    return data;
}

// ============================================================================
// CSV Output
// ============================================================================

class CSVWriter {
public:
    explicit CSVWriter(const std::string& filename)
        : m_file(filename) {
        if (!m_file.is_open()) {
            throw std::runtime_error(std::format("Failed to open file: {}", filename));
        }
        // Write header
        m_file << "mode,pattern,latency_ms,rtt_ns,connect_ns,bytes_sent,bytes_received,messages,success\n";
    }

    void write_result(const ModeConfig& config,
                      std::chrono::milliseconds artificial_latency,
                      const HandshakeTiming& timing) {
        m_file << config.mode << ","
               << config.mode << ","  // pattern name same as mode
               << artificial_latency.count() << ","
               << timing.total_rtt.count() << ","
               << timing.connect_time.count() << ","
               << timing.bytes_sent << ","
               << timing.bytes_received << ","
               << timing.message_count << ","
               << (timing.success ? "true" : "false") << "\n";
        m_file.flush();
    }

    ~CSVWriter() {
        if (m_file.is_open()) {
            m_file.close();
        }
    }

private:
    std::ofstream m_file;
};

// ============================================================================
// Latency Injection
// ============================================================================

class LatencyInjector {
public:
    explicit LatencyInjector(std::chrono::milliseconds delay)
        : m_delay(delay) {}

    void inject() const {
        if (m_delay.count() > 0) {
            std::this_thread::sleep_for(m_delay);
        }
    }

    std::chrono::milliseconds get_delay() const { return m_delay; }

private:
    std::chrono::milliseconds m_delay;
};

// ============================================================================
// Prologue for Mode Binding
// ============================================================================

inline std::vector<std::uint8_t> create_prologue(std::string_view mode) {
    std::string prologue_str = std::format("NOISEPQC_BENCH:{}", mode);
    return std::vector<std::uint8_t>(prologue_str.begin(), prologue_str.end());
}

// ============================================================================
// Statistics Helpers
// ============================================================================

struct BenchmarkStats {
    double mean_ns{0};
    double std_dev_ns{0};
    double min_ns{0};
    double max_ns{0};
    double p50_ns{0};
    double p95_ns{0};
    double p99_ns{0};
    std::size_t count{0};
    std::size_t errors{0};
};

inline BenchmarkStats calculate_stats(std::vector<HandshakeTiming>& timings) {
    BenchmarkStats stats;

    // Filter successful timings
    std::vector<double> rtt_values;
    for (const auto& t : timings) {
        if (t.success) {
            rtt_values.push_back(static_cast<double>(t.total_rtt.count()));
        } else {
            stats.errors++;
        }
    }

    stats.count = rtt_values.size();
    if (stats.count == 0) return stats;

    // Sort for percentiles
    std::ranges::sort(rtt_values);

    // Calculate mean
    double sum = 0;
    for (double v : rtt_values) sum += v;
    stats.mean_ns = sum / static_cast<double>(stats.count);

    // Calculate std dev
    double sq_sum = 0;
    for (double v : rtt_values) {
        double diff = v - stats.mean_ns;
        sq_sum += diff * diff;
    }
    stats.std_dev_ns = std::sqrt(sq_sum / static_cast<double>(stats.count));

    // Min/max
    stats.min_ns = rtt_values.front();
    stats.max_ns = rtt_values.back();

    // Percentiles
    auto percentile = [&](double p) -> double {
        std::size_t idx = static_cast<std::size_t>(p * static_cast<double>(stats.count - 1));
        return rtt_values[idx];
    };

    stats.p50_ns = percentile(0.50);
    stats.p95_ns = percentile(0.95);
    stats.p99_ns = percentile(0.99);

    return stats;
}

} // namespace NoiseBench::Network

#endif // NOISEPQC_BENCH_NETWORK_COMMON_HPP
