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
// Pattern Validation Tests using Catch2 v3
//

#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_session.hpp>

import std;
import noise;

using namespace Noise;

int main(int argc, char* argv[]) {
    // Disable all logging during tests for clean output
    Noise::DisableAllLogging();
    return Catch::Session().run(argc, argv);
}

TEST_CASE("Built-in Pattern Validity", "[pattern][validity]") {
    // Test all patterns in the registry for validity
    for (const auto& registry = GetPatternRegistry();
        const auto& [name, pattern] : registry) {
        DYNAMIC_SECTION(name) {
            auto result = HandshakePattern::IsValid(pattern);
            REQUIRE(result.has_value());
        }
    }
}

TEST_CASE("Pattern - isOneWay matches the message count", "[pattern][oneway]") {
    // Every registered pattern: the flag agrees with the message count (Noise spec Section 7.4)
    for (const auto& [name, pattern] : GetPatternRegistry()) {
        INFO(name);
        CHECK(pattern.isOneWay == (pattern.messages.size() == 1));
    }

    // IsValid rejects a flag that disagrees with the message count, in both directions
    HandshakePattern twoWayFlaggedOneWay = NN;
    twoWayFlaggedOneWay.isOneWay = true;
    const auto nnResult = HandshakePattern::IsValid(twoWayFlaggedOneWay);
    REQUIRE_FALSE(nnResult.has_value());
    CHECK(nnResult.error() == "isOneWay does not match the message count");

    HandshakePattern oneWayUnflagged = N;
    oneWayUnflagged.isOneWay = false;
    const auto nResult = HandshakePattern::IsValid(oneWayUnflagged);
    REQUIRE_FALSE(nResult.has_value());
    CHECK(nResult.error() == "isOneWay does not match the message count");
}

// A token list as docs/PatternGuide.md writes it, for example "e, es, s, ss"
static std::string JoinTokens(const std::vector<Token>& tokens) {
    std::string out;
    for (const auto token : tokens) {
        if (!out.empty()) {
            out += ", ";
        }
        out += to_string(token);
    }
    return out;
}

// A pattern in the PatternGuide's notation, pre-messages included, so that a failed comparison
// prints both sequences, for example "<- s | ... | -> e, es, e1, s, ss | <- e, ee, ekem1, se"
static std::string RenderPattern(const HandshakePattern& pattern) {
    std::vector<std::string> parts;
    if (!pattern.pre_initiator.empty()) {
        parts.push_back("-> " + JoinTokens(pattern.pre_initiator));
    }
    if (!pattern.pre_responder.empty()) {
        parts.push_back("<- " + JoinTokens(pattern.pre_responder));
    }
    if (!parts.empty()) {
        parts.emplace_back("...");
    }
    for (std::size_t i = 0; i < pattern.messages.size(); ++i) {
        parts.push_back((i % 2 == 0 ? "-> " : "<- ") + JoinTokens(pattern.messages[i].tokens));
    }
    std::string out;
    for (const auto& part : parts) {
        if (!out.empty()) {
            out += " | ";
        }
        out += part;
    }
    return out;
}

// The registered pattern of that name (the test case stops if there is none)
static const HandshakePattern& RegisteredPattern(const std::string_view name) {
    const auto& registry = GetPatternRegistry();
    INFO("registered pattern " << name);
    REQUIRE(registry.contains(std::string{name}));
    return registry.at(std::string{name});
}

TEST_CASE("Pattern - PQ token sequences", "[pattern][golden][pq]") {
    // docs/PatternGuide.md, "PQ One-Way Patterns" and "PQ Interactive Patterns"
    const std::vector<std::pair<std::string_view, std::string_view>> golden{
        {"pqN", "<- s | ... | -> skem"},
        {"pqNN", "-> e | <- ekem"},
        {"pqNK", "<- s | ... | -> skem, e | <- ekem"},
        {"pqNX", "-> e | <- ekem, s | -> skem"},
        {"pqXN", "-> e | <- ekem | -> s | <- skem"},
        {"pqXK", "<- s | ... | -> skem, e | <- ekem | -> s | <- skem"},
        {"pqXX", "-> e | <- ekem, s | -> skem, s | <- skem"},
        {"pqKN", "-> s | ... | -> e | <- ekem, skem"},
        {"pqKK", "-> s | <- s | ... | -> skem, e | <- ekem, skem"},
        {"pqKX", "-> s | ... | -> e | <- ekem, skem, s | -> skem"},
        {"pqIN", "-> e, s | <- ekem, skem"},
        {"pqIK", "<- s | ... | -> skem, e, s | <- ekem, skem"},
        {"pqIX", "-> e, s | <- ekem, skem, s | -> skem"},
    };
    REQUIRE(golden.size() == 13);
    for (const auto& [name, expected] : golden) {
        INFO(name);
        CHECK(RenderPattern(RegisteredPattern(name)) == expected);
    }
}

TEST_CASE("Pattern - interactive HFS token sequences", "[pattern][golden][hfs]") {
    // docs/PatternGuide.md, "Hybrid Forward Secrecy (HFS) Patterns"
    const std::vector<std::pair<std::string_view, std::string_view>> golden{
        {"NNhfs", "-> e, e1 | <- e, ee, ekem1"},
        {"NKhfs", "<- s | ... | -> e, es, e1 | <- e, ee, ekem1"},
        {"NXhfs", "-> e, e1 | <- e, ee, ekem1, s, es"},
        {"XNhfs", "-> e, e1 | <- e, ee, ekem1 | -> s, se"},
        {"XKhfs", "<- s | ... | -> e, es, e1 | <- e, ee, ekem1 | -> s, se"},
        {"XXhfs", "-> e, e1 | <- e, ee, ekem1, s, es | -> s, se"},
        {"KNhfs", "-> s | ... | -> e, e1 | <- e, ee, ekem1, se"},
        {"KKhfs", "-> s | <- s | ... | -> e, es, e1, ss | <- e, ee, ekem1, se"},
        {"KXhfs", "-> s | ... | -> e, e1 | <- e, ee, ekem1, se, s, es"},
        {"INhfs", "-> e, e1, s | <- e, ee, ekem1, se"},
        {"IKhfs", "<- s | ... | -> e, es, e1, s, ss | <- e, ee, ekem1, se"},
        {"IXhfs", "-> e, e1, s | <- e, ee, ekem1, se, s, es"},
    };
    REQUIRE(golden.size() == 12);
    for (const auto& [name, expected] : golden) {
        INFO(name);
        CHECK(RenderPattern(RegisteredPattern(name)) == expected);
    }
}

TEST_CASE("Pattern - position of e1 and ekem1 in the HFS patterns", "[pattern][hfs]") {
    // The index of a token in a message (the message's size if the token is absent)
    const auto position = [](const std::vector<Token>& tokens, const Token token) {
        return static_cast<std::size_t>(std::ranges::find(tokens, token) - tokens.begin());
    };

    // Message 1 performs a DH in these four, so e1 follows the first DH token after e
    const std::vector<std::pair<std::string_view, std::size_t>> e1Positions{
        {"NKhfs", 2},  // -> e, es, e1
        {"XKhfs", 2},  // -> e, es, e1
        {"KKhfs", 2},  // -> e, es, e1, ss
        {"IKhfs", 2},  // -> e, es, e1, s, ss
    };
    for (const auto& [name, expected] : e1Positions) {
        INFO(name);
        const auto& pattern = RegisteredPattern(name);
        REQUIRE_FALSE(pattern.messages.empty());
        CHECK(position(pattern.messages[0].tokens, Token_e1) == expected);
    }

    // Every HFS pattern: one e1 and one ekem1; e1 in message 1, right after the first DH token after
    // e, or right after e when no DH follows it; ekem1 in message 2, right after ee
    const auto isDH = [](const Token token) {
        return token == Token_ee || token == Token_es || token == Token_se || token == Token_ss;
    };
    std::size_t hfsPatterns = 0;
    for (const auto& [name, pattern] : GetPatternRegistry()) {
        if (!name.ends_with("hfs")) {
            continue;
        }
        ++hfsPatterns;
        INFO(name << ": " << RenderPattern(pattern));
        std::size_t e1Tokens = 0;
        std::size_t ekem1Tokens = 0;
        for (const auto& message : pattern.messages) {
            e1Tokens += static_cast<std::size_t>(std::ranges::count(message.tokens, Token_e1));
            ekem1Tokens += static_cast<std::size_t>(std::ranges::count(message.tokens, Token_ekem1));
        }
        CHECK(e1Tokens == 1);
        CHECK(ekem1Tokens == 1);
        REQUIRE(pattern.messages.size() >= 2);

        const auto& first = pattern.messages[0].tokens;
        REQUIRE(position(first, Token_e) < first.size());
        std::size_t expectedE1 = position(first, Token_e) + 1;
        for (std::size_t i = expectedE1; i < first.size(); ++i) {
            if (isDH(first[i])) {
                expectedE1 = i + 1;
                break;
            }
        }
        CHECK(position(first, Token_e1) == expectedE1);

        const auto& second = pattern.messages[1].tokens;
        REQUIRE(position(second, Token_ee) < second.size());
        CHECK(position(second, Token_ekem1) == position(second, Token_ee) + 1);
    }
    CHECK(hfsPatterns == 35);
}

TEST_CASE("Pattern - deferred HFS token sequences", "[pattern][golden][hfs]") {
    // The Noise HFS extension's two rules applied to the Noise specification's 23 deferred patterns:
    // e1 directly after the first DH that follows e in its message (else directly after e), and
    // ekem1 directly after the first ee
    const std::vector<std::pair<std::string_view, std::string_view>> golden{
        {"NK1hfs", "<- s | ... | -> e, e1 | <- e, ee, ekem1, es"},
        {"NX1hfs", "-> e, e1 | <- e, ee, ekem1, s | -> es"},
        {"X1Nhfs", "-> e, e1 | <- e, ee, ekem1 | -> s | <- se"},
        {"X1Khfs", "<- s | ... | -> e, es, e1 | <- e, ee, ekem1 | -> s | <- se"},
        {"XK1hfs", "<- s | ... | -> e, e1 | <- e, ee, ekem1, es | -> s, se"},
        {"X1K1hfs", "<- s | ... | -> e, e1 | <- e, ee, ekem1, es | -> s | <- se"},
        {"X1Xhfs", "-> e, e1 | <- e, ee, ekem1, s, es | -> s | <- se"},
        {"XX1hfs", "-> e, e1 | <- e, ee, ekem1, s | -> es, s, se"},
        {"X1X1hfs", "-> e, e1 | <- e, ee, ekem1, s | -> es, s | <- se"},
        {"K1Nhfs", "-> s | ... | -> e, e1 | <- e, ee, ekem1 | -> se"},
        {"K1Khfs", "-> s | <- s | ... | -> e, es, e1 | <- e, ee, ekem1 | -> se"},
        {"KK1hfs", "-> s | <- s | ... | -> e, e1 | <- e, ee, ekem1, se, es"},
        {"K1K1hfs", "-> s | <- s | ... | -> e, e1 | <- e, ee, ekem1, es | -> se"},
        {"K1Xhfs", "-> s | ... | -> e, e1 | <- e, ee, ekem1, s, es | -> se"},
        {"KX1hfs", "-> s | ... | -> e, e1 | <- e, ee, ekem1, se, s | -> es"},
        {"K1X1hfs", "-> s | ... | -> e, e1 | <- e, ee, ekem1, s | -> se, es"},
        {"I1Nhfs", "-> e, e1, s | <- e, ee, ekem1 | -> se"},
        {"I1Khfs", "<- s | ... | -> e, es, e1, s | <- e, ee, ekem1 | -> se"},
        {"IK1hfs", "<- s | ... | -> e, e1, s | <- e, ee, ekem1, se, es"},
        {"I1K1hfs", "<- s | ... | -> e, e1, s | <- e, ee, ekem1, es | -> se"},
        {"I1Xhfs", "-> e, e1, s | <- e, ee, ekem1, s, es | -> se"},
        {"IX1hfs", "-> e, e1, s | <- e, ee, ekem1, se, s | -> es"},
        {"I1X1hfs", "-> e, e1, s | <- e, ee, ekem1, s | -> se, es"},
    };
    REQUIRE(golden.size() == 23);
    for (const auto& [name, expected] : golden) {
        INFO(name);
        CHECK(RenderPattern(RegisteredPattern(name)) == expected);
    }
}

TEST_CASE("Pattern - interactive base token sequences", "[pattern][golden]") {
    // The Noise specification: the 12 fundamental interactive patterns (section 7.5) and the 23
    // deferred patterns (appendix 18.1). Every HFS pattern is built from one of these.
    const std::vector<std::pair<std::string_view, std::string_view>> golden{
        {"NN", "-> e | <- e, ee"},
        {"NK", "<- s | ... | -> e, es | <- e, ee"},
        {"NX", "-> e | <- e, ee, s, es"},
        {"XN", "-> e | <- e, ee | -> s, se"},
        {"XK", "<- s | ... | -> e, es | <- e, ee | -> s, se"},
        {"XX", "-> e | <- e, ee, s, es | -> s, se"},
        {"KN", "-> s | ... | -> e | <- e, ee, se"},
        {"KK", "-> s | <- s | ... | -> e, es, ss | <- e, ee, se"},
        {"KX", "-> s | ... | -> e | <- e, ee, se, s, es"},
        {"IN", "-> e, s | <- e, ee, se"},
        {"IK", "<- s | ... | -> e, es, s, ss | <- e, ee, se"},
        {"IX", "-> e, s | <- e, ee, se, s, es"},
        {"NK1", "<- s | ... | -> e | <- e, ee, es"},
        {"NX1", "-> e | <- e, ee, s | -> es"},
        {"X1N", "-> e | <- e, ee | -> s | <- se"},
        {"X1K", "<- s | ... | -> e, es | <- e, ee | -> s | <- se"},
        {"XK1", "<- s | ... | -> e | <- e, ee, es | -> s, se"},
        {"X1K1", "<- s | ... | -> e | <- e, ee, es | -> s | <- se"},
        {"X1X", "-> e | <- e, ee, s, es | -> s | <- se"},
        {"XX1", "-> e | <- e, ee, s | -> es, s, se"},
        {"X1X1", "-> e | <- e, ee, s | -> es, s | <- se"},
        {"K1N", "-> s | ... | -> e | <- e, ee | -> se"},
        {"K1K", "-> s | <- s | ... | -> e, es | <- e, ee | -> se"},
        {"KK1", "-> s | <- s | ... | -> e | <- e, ee, se, es"},
        {"K1K1", "-> s | <- s | ... | -> e | <- e, ee, es | -> se"},
        {"K1X", "-> s | ... | -> e | <- e, ee, s, es | -> se"},
        {"KX1", "-> s | ... | -> e | <- e, ee, se, s | -> es"},
        {"K1X1", "-> s | ... | -> e | <- e, ee, s | -> se, es"},
        {"I1N", "-> e, s | <- e, ee | -> se"},
        {"I1K", "<- s | ... | -> e, es, s | <- e, ee | -> se"},
        {"IK1", "<- s | ... | -> e, s | <- e, ee, se, es"},
        {"I1K1", "<- s | ... | -> e, s | <- e, ee, es | -> se"},
        {"I1X", "-> e, s | <- e, ee, s, es | -> se"},
        {"IX1", "-> e, s | <- e, ee, se, s | -> es"},
        {"I1X1", "-> e, s | <- e, ee, s | -> se, es"},
    };
    REQUIRE(golden.size() == 35);
    for (const auto& [name, expected] : golden) {
        INFO(name);
        CHECK(RenderPattern(RegisteredPattern(name)) == expected);
    }
}

TEST_CASE("Pattern - an HFS pattern without e1 and ekem1 is its base pattern", "[pattern][hfs]") {
    // The hfs modifier only inserts e1 and ekem1: every other token of the base pattern stays in
    // its message, in the same order
    std::size_t hfsPatterns = 0;
    for (const auto& [name, pattern] : GetPatternRegistry()) {
        if (!name.ends_with("hfs")) {
            continue;
        }
        ++hfsPatterns;
        std::string_view baseName{name};
        baseName.remove_suffix(3);
        INFO(name << ": " << RenderPattern(pattern));
        const auto& base = RegisteredPattern(baseName);

        auto stripped = pattern;
        for (auto& message : stripped.messages) {
            std::erase_if(message.tokens, [](const Token token) {
                return token == Token_e1 || token == Token_ekem1;
            });
        }
        CHECK(RenderPattern(stripped) == RenderPattern(base));
    }
    CHECK(hfsPatterns == 35);
}

TEST_CASE("Pattern - pre-messages", "[pattern][premessage]") {
    // The Noise specification, sections 7.4 and 7.5: each pattern's initiator and responder
    // pre-message
    struct PreMessages {
        std::string_view name;
        std::string_view initiator;
        std::string_view responder;
    };
    const std::vector<PreMessages> expected{
        {"N", "", "s"},
        {"K", "s", "s"},
        {"X", "", "s"},
        {"NN", "", ""},
        {"NK", "", "s"},
        {"NX", "", ""},
        {"KN", "s", ""},
        {"KK", "s", "s"},
        {"KX", "s", ""},
        {"XN", "", ""},
        {"XK", "", "s"},
        {"XX", "", ""},
        {"IN", "", ""},
        {"IK", "", "s"},
        {"IX", "", ""},
    };
    REQUIRE(expected.size() == 15);
    for (const auto& [name, initiator, responder] : expected) {
        INFO(name);
        const auto& pattern = RegisteredPattern(name);
        CHECK(JoinTokens(pattern.pre_initiator) == initiator);
        CHECK(JoinTokens(pattern.pre_responder) == responder);
    }

    // Every HFS and PSK pattern has its base pattern's pre-messages
    std::size_t hfsPatterns = 0;
    std::size_t pskPatterns = 0;
    for (const auto& [name, pattern] : GetPatternRegistry()) {
        std::string_view base{name};
        if (name.ends_with("hfs")) {
            base.remove_suffix(3);
            ++hfsPatterns;
        } else if (const auto psk = name.find("psk"); psk != std::string::npos) {
            base = base.substr(0, psk);
            ++pskPatterns;
        } else {
            continue;
        }
        INFO(name << " (base " << base << ")");
        const auto& basePattern = RegisteredPattern(base);
        CHECK(JoinTokens(pattern.pre_initiator) == JoinTokens(basePattern.pre_initiator));
        CHECK(JoinTokens(pattern.pre_responder) == JoinTokens(basePattern.pre_responder));
    }
    CHECK(hfsPatterns == 35);
    CHECK(pskPatterns == 21);
}

TEST_CASE("Pattern - PSK modifier", "[pattern][psk]") {
    // MakePSK: psk0 opens message 1, pskN (N > 0) closes message N, and every other token stays
    for (const HandshakePattern* base : {&NN, &NK, &XX}) {
        for (const std::size_t index : {std::size_t{0}, std::size_t{1}, std::size_t{2}}) {
            const auto modifier = std::format("psk{}", index);
            INFO(base->String() << " with " << modifier);
            const auto pattern = MakePSK(*base, modifier);
            CHECK(pattern.String() == std::format("{}{}", base->String(), modifier));
            CHECK(static_cast<int>(pattern.numPSKs) == 1);
            CHECK(HandshakePattern::IsValid(pattern).has_value());
            REQUIRE(pattern.messages.size() == base->messages.size());

            const std::size_t pskMessage = index == 0 ? 0 : index - 1;
            for (std::size_t i = 0; i < pattern.messages.size(); ++i) {
                INFO("message " << i + 1);
                auto expected = JoinTokens(base->messages[i].tokens);
                if (i == pskMessage) {
                    expected = index == 0 ? "psk, " + expected : expected + ", psk";
                }
                CHECK(JoinTokens(pattern.messages[i].tokens) == expected);
            }
        }
    }

    // Every registered PSK pattern holds exactly numPSKs psk tokens
    std::size_t pskPatterns = 0;
    for (const auto& [name, pattern] : GetPatternRegistry()) {
        if (name.find("psk") == std::string::npos) {
            continue;
        }
        ++pskPatterns;
        INFO(name << ": " << RenderPattern(pattern));
        std::size_t pskTokens = 0;
        for (const auto& message : pattern.messages) {
            pskTokens += static_cast<std::size_t>(std::ranges::count(message.tokens, Token_psk));
        }
        CHECK(static_cast<int>(pattern.numPSKs) > 0);
        CHECK(pskTokens == static_cast<std::size_t>(pattern.numPSKs));
    }
    CHECK(pskPatterns == 21);
}

TEST_CASE("Pattern - registry and names", "[pattern][registry]") {
    const auto& registry = GetPatternRegistry();
    CHECK(registry.size() == 107);

    // 59 classical (one-way, fundamental, deferred and PSK), 13 PQ and 35 HFS patterns, by name;
    // each is registered under its own name
    std::size_t classical = 0;
    std::size_t pq = 0;
    std::size_t hfs = 0;
    for (const auto& [name, pattern] : registry) {
        INFO(name);
        CHECK(name == pattern.String());
        if (name.starts_with("pq")) {
            ++pq;
        } else if (name.ends_with("hfs")) {
            ++hfs;
        } else {
            ++classical;
        }
    }
    CHECK(classical == 59);
    CHECK(pq == 13);
    CHECK(hfs == 35);

    // An unknown name, or a known one in another case, is not registered
    CHECK_FALSE(registry.contains("ZZ"));
    CHECK_FALSE(registry.contains("xx"));

    CHECK(to_string(Token_invalid) == "invalid");
    CHECK(to_string(Token_e) == "e");
    CHECK(to_string(Token_s) == "s");
    CHECK(to_string(Token_ee) == "ee");
    CHECK(to_string(Token_es) == "es");
    CHECK(to_string(Token_se) == "se");
    CHECK(to_string(Token_ss) == "ss");
    CHECK(to_string(Token_ekem) == "ekem");
    CHECK(to_string(Token_skem) == "skem");
    CHECK(to_string(Token_e1) == "e1");
    CHECK(to_string(Token_ekem1) == "ekem1");
    CHECK(to_string(Token_psk) == "psk");
}

// IsValid accepts the registered pattern `base` and rejects it after `change`
static void CheckRejected(const std::string_view base, const auto& change) {
    auto pattern = RegisteredPattern(base);
    REQUIRE(HandshakePattern::IsValid(pattern).has_value());
    change(pattern);
    const auto result = HandshakePattern::IsValid(pattern);
    INFO(RenderPattern(pattern) << ": " << (result ? std::string{"accepted"} : result.error()));
    CHECK_FALSE(result.has_value());
}

TEST_CASE("Pattern - IsValid rejects broken patterns", "[pattern][validity]") {
    // Each case is a valid registered pattern with one change that breaks one rule
    SECTION("a party sends e twice: -> e, e | <- e, ee") {
        CheckRejected("NN", [](HandshakePattern& p) { p.messages[0].tokens = {Token_e, Token_e}; });
    }
    SECTION("a DH before both keys exist: -> e, ee | <- e") {
        CheckRejected("NN", [](HandshakePattern& p) {
            p.messages[0].tokens = {Token_e, Token_ee};
            p.messages[1].tokens = {Token_e};
        });
    }
    SECTION("skem before the peer's s: pqNK without its pre-message") {
        CheckRejected("pqNK", [](HandshakePattern& p) { p.pre_responder.clear(); });
    }
    SECTION("ekem1 without e1: NNhfs without its e1") {
        CheckRejected("NNhfs", [](HandshakePattern& p) { std::erase(p.messages[0].tokens, Token_e1); });
    }
    SECTION("e1 before e: -> e1, e | <- e, ee, ekem1") {
        CheckRejected("NNhfs", [](HandshakePattern& p) { p.messages[0].tokens = {Token_e1, Token_e}; });
    }
    SECTION("no DH or KEM at all: -> e | <- e") {
        CheckRejected("NN", [](HandshakePattern& p) { p.messages[1].tokens = {Token_e}; });
    }
}

TEST_CASE("Pattern - IsValid rejects e1 without ekem1", "[pattern][validity][hfs]") {
    // A KEM public key that nothing encapsulates to: NNhfs without its ekem1
    auto pattern = RegisteredPattern("NNhfs");
    REQUIRE(HandshakePattern::IsValid(pattern).has_value());
    std::erase(pattern.messages[1].tokens, Token_ekem1);
    REQUIRE(RenderPattern(pattern) == "-> e, e1 | <- e, ee");

    const auto result = HandshakePattern::IsValid(pattern);
    REQUIRE_FALSE(result.has_value());
    CHECK(result.error() == "HFS e1 requires an ekem1");
}

// What ApplyHFSModifier throws for `base`: the NoiseError's text, or "" when it returns a pattern
static std::string HfsModifierError(const HandshakePattern& base) {
    try {
        static_cast<void>(ApplyHFSModifier(base));
    } catch (const NoiseError& error) {
        return error.what();
    }
    return {};
}

TEST_CASE("Pattern - ApplyHFSModifier refuses a base that cannot become an HFS pattern", "[pattern][hfs][error]") {
    SECTION("a base without ee gets no ekem1: the one-way patterns and a PQ pattern") {
        for (const HandshakePattern* base : {&N, &K, &X, &pqNN}) {
            INFO(base->String() << ": " << RenderPattern(*base));
            CHECK_THROWS_AS(ApplyHFSModifier(*base), NoiseError);
            CHECK(HfsModifierError(*base) == "HFS base pattern needs both e and ee");
        }
    }
    SECTION("a base that already has e1 and ekem1: NNhfs") {
        const auto& base = RegisteredPattern("NNhfs");
        CHECK_THROWS_AS(ApplyHFSModifier(base), NoiseError);
        CHECK(HfsModifierError(base) == "HFS base pattern already has HFS tokens");
    }
    SECTION("each of the 35 interactive bases still gives its registered HFS pattern") {
        std::size_t hfsPatterns = 0;
        for (const auto& [name, pattern] : GetPatternRegistry()) {
            if (!name.ends_with("hfs")) {
                continue;
            }
            ++hfsPatterns;
            std::string_view baseName{name};
            baseName.remove_suffix(3);
            INFO(name);
            const auto made = ApplyHFSModifier(RegisteredPattern(baseName));
            CHECK(made.String() == name);
            CHECK(RenderPattern(made) == RenderPattern(pattern));
            CHECK(HandshakePattern::IsValid(made).has_value());
        }
        CHECK(hfsPatterns == 35);
    }
}
