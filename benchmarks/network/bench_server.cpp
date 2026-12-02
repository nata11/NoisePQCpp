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
// NoisePQC++ Network Benchmark Server
// Handles handshakes for benchmarking purposes
//

#include "bench_network_common.hpp"

import std;
import noise;

using namespace Noise;
using namespace NoiseBench::Network;

// ============================================================================
// Benchmark Server
// ============================================================================

class BenchServer {
public:
    BenchServer(asio::io_context& io_context,
                const ModeConfig& config,
                std::uint16_t port,
                StaticKeys keys,
                std::optional<std::size_t> max_connections = std::nullopt,
                bool quiet = false)
        : acceptor_(io_context, tcp::endpoint(tcp::v4(), port))
        , config_(config)
        , protocol_(config.protocol_str)
        , prologue_(create_prologue(config.mode))
        , server_static_(std::move(keys.local))
        , remote_static_(std::move(keys.remote))
        , max_connections_(max_connections)
        , quiet_(quiet) {

        // Generate server's static keypair if the pattern has one and no key file was given
        if (server_static_.IsEmpty() && pattern_needs_static(config.mode)) {
            server_static_ = protocol_.dh.GenerateKeypair();
        }

        if (!quiet_) {
            std::println("Benchmark Server Started");
            std::println("  Mode:     {} ({})", config_.mode, config_.description);
            std::println("  Protocol: {}", protocol_.String());
            std::println("  Port:     {}", port);
            if (max_connections_) {
                std::println("  Max Connections: {}", *max_connections_);
            }
        }
    }

    // Serves connections until --count of them were accepted (forever without --count).
    // Every accepted connection counts, whether its handshake succeeds or not, so a failed
    // session cannot leave the server waiting for one more.
    // Returns the number of failed sessions.
    std::size_t run() {
        std::size_t connection_count = 0;
        std::size_t failed_sessions = 0;

        while (!max_connections_ || connection_count < *max_connections_) {
            tcp::socket socket(acceptor_.get_executor());
            acceptor_.accept(socket);
            connection_count++;

            try {
                handle_client(socket);
            } catch (const std::exception& e) {
                failed_sessions++;
                if (!quiet_) {
                    std::println("Session error: {}", e.what());
                }
            }
        }

        if (!quiet_) {
            std::println("Server finished after {} connections", connection_count);
        }
        if (failed_sessions > 0) {
            std::println(stderr, "{}/{} sessions failed", failed_sessions, connection_count);
        }
        return failed_sessions;
    }

    // Get the server's static public key (for IK and KK, where the initiator knows it in advance)
    const PublicKey& get_static_public_key() const {
        return server_static_.public_key;
    }

private:
    void handle_client(tcp::socket& socket) {
        if (!quiet_) {
            auto remote = socket.remote_endpoint();
            std::println("Client connected from {}:{}", remote.address().to_string(), remote.port());
        }

        perform_handshake(socket);
    }

    void perform_handshake(tcp::socket& socket) {
        // Create handshake state
        HandshakeConfig hs_config{
            .protocol = protocol_,
            .isInitiator = false,
            .prologue = prologue_,
            .localStatic = server_static_
        };

        // KK patterns: the client's static key is pre-known (--remote-static)
        if (responder_needs_remote_static(config_.mode)) {
            hs_config.remoteStatic = remote_static_;
        }

        HandshakeState hs(hs_config);

        // Execute handshake messages
        while (!hs.GetStatus().IsComplete()) {
            if (!hs.IsInitiator()) {
                // Responder: read first, then write (except for first message)
                auto msg = recv_framed(socket);
                hs.ReadMessage(msg);

                if (!hs.GetStatus().IsComplete()) {
                    auto response = hs.WriteMessage({});
                    send_framed(socket, response);
                }
            }
        }

        if (!quiet_) {
            std::println("Handshake complete");
        }
    }

    tcp::acceptor acceptor_;
    ModeConfig config_;
    Protocol protocol_;
    std::vector<std::uint8_t> prologue_;
    KeyPair server_static_;
    PublicKey remote_static_;
    std::optional<std::size_t> max_connections_;
    bool quiet_;
};

// ============================================================================
// Main
// ============================================================================

void print_usage(const char* program) {
    std::println("Usage: {} [options]", program);
    std::println("\nOptions:");
    std::println("  --mode <mode>     Handshake mode (required)");
    std::println("                    Classical: nn, xx, ik, kk");
    std::println("                    PQ: pqnn, pqxx, pqik, pqkk");
    std::println("                    HFS: nnhfs, xxhfs, ikhfs, kkhfs");
    std::println("  --port <port>     Server port (default: {})", DEFAULT_PORT);
    std::println("  --count <n>       Connections to accept before exit (default: unlimited)");
    std::println("  --keygen <dir>    Write the key files of --mode into <dir> (server.key,");
    std::println("                    server.pub, client.key, client.pub) and exit without");
    std::println("                    listening. An existing file is not overwritten.");
    std::println("  --static-key <file>");
    std::println("                    The server's static key pair (server.key).");
    std::println("                    Required in ik, kk, pqik, pqkk, ikhfs, kkhfs. Without it,");
    std::println("                    xx, pqxx and xxhfs generate a fresh one.");
    std::println("  --remote-static <file>");
    std::println("                    The client's static public key (client.pub).");
    std::println("                    Required in kk, pqkk, kkhfs.");
    std::println("  --quiet           Suppress output except errors");
    std::println("  --help            Show this help");
    std::println("\nAn option the mode does not use is ignored with a warning.");
    std::println("\nExit status: 0 if every session's handshake succeeded; 1 if one failed, or on");
    std::println("a usage or key file error. Every accepted connection counts toward --count.");
}

int main(int argc, char* argv[]) {
    std::string mode;
    std::uint16_t port = DEFAULT_PORT;
    std::optional<std::size_t> max_connections;
    std::string keygen_dir;
    std::string static_key_file;
    std::string remote_static_file;
    bool quiet = false;

    // Parse arguments
    for (int i = 1; i < argc; ++i) {
        std::string_view arg = argv[i];
        if (arg == "--mode" && i + 1 < argc) {
            mode = argv[++i];
        } else if (arg == "--port" && i + 1 < argc) {
            port = static_cast<std::uint16_t>(std::stoi(argv[++i]));
        } else if (arg == "--count" && i + 1 < argc) {
            max_connections = static_cast<std::size_t>(std::stoi(argv[++i]));
        } else if (arg == "--keygen" || arg == "--static-key" || arg == "--remote-static") {
            if (i + 1 >= argc) {
                std::println(stderr, "Error: {} needs a {}", arg, arg == "--keygen" ? "directory" : "file");
                return 1;
            }
            (arg == "--keygen" ? keygen_dir
             : arg == "--static-key" ? static_key_file : remote_static_file) = argv[++i];
        } else if (arg == "--quiet") {
            quiet = true;
        } else if (arg == "--help") {
            print_usage(argv[0]);
            return 0;
        }
    }

    if (mode.empty()) {
        std::println(stderr, "Error: --mode is required");
        print_usage(argv[0]);
        return 1;
    }

    try {
        auto config = get_mode_config(mode);

        if (!keygen_dir.empty()) {
            generate_key_files(config, keygen_dir);
            if (!quiet) {
                std::println("Key files for mode {} written to {}", config.mode, keygen_dir);
            }
            return 0;
        }

        // Key files are read, and a missing required option is an error, before listening
        auto keys = load_static_keys(config, false, static_key_file, remote_static_file);

        asio::io_context io_context;
        BenchServer server(io_context, config, port, std::move(keys), max_connections, quiet);
        if (server.run() > 0) {
            return 1;
        }
    } catch (const std::exception& e) {
        std::println(stderr, "Error: {}", e.what());
        return 1;
    }

    return 0;
}
