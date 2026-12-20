#include "../../src/dsp/DspCommon.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using Catch::Matchers::WithinAbs;
using namespace cartucho::dsp;

TEST_CASE("dB e ganho são inversos", "[dsp][common]") {
    REQUIRE_THAT(dbToGain(0.0f), WithinAbs(1.0, 1e-6));
    REQUIRE_THAT(dbToGain(-6.0206f), WithinAbs(0.5, 1e-4));
    REQUIRE_THAT(gainToDb(dbToGain(-12.0f)), WithinAbs(-12.0, 1e-4));
}

TEST_CASE("flushDenormal zera subnormais e preserva o resto", "[dsp][common]") {
    REQUIRE(flushDenormal(1.0e-38f) == 0.0f);
    REQUIRE(flushDenormal(-1.0e-38f) == 0.0f);
    REQUIRE(flushDenormal(0.25f) == 0.25f);
}

TEST_CASE("OnePoleSmoother converge ao alvo sem estouro", "[dsp][common]") {
    for (const double sr : {44100.0, 48000.0, 96000.0}) {
        OnePoleSmoother s;
        s.prepare(sr, 0.010f);
        s.reset(0.0f);
        s.setTarget(1.0f);
        float prev = 0.0f;
        for (int i = 0; i < static_cast<int>(sr); ++i) {
            const float v = s.next();
            REQUIRE(v >= prev);
            REQUIRE(v <= 1.0f);
            prev = v;
        }
        REQUIRE_THAT(s.current(), WithinAbs(1.0, 1e-4));
    }
}

TEST_CASE("OnePoleSmoother com tempo 10 ms atinge 63% em ~10 ms", "[dsp][common]") {
    const double sr = 48000.0;
    OnePoleSmoother s;
    s.prepare(sr, 0.010f);
    s.reset(0.0f);
    s.setTarget(1.0f);
    const int n = static_cast<int>(0.010 * sr);
    float v = 0.0f;
    for (int i = 0; i < n; ++i) {
        v = s.next();
    }
    REQUIRE_THAT(v, WithinAbs(0.632, 0.02));
}
