#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <vector>

#include "setlist/Setlist.h"

using namespace cartucho;

namespace {

juce::File culto() {
    return juce::File(CARTUCHO_SOURCE_DIR).getChildFile("tests/fixtures/setlist/culto-domingo.json");
}

} // namespace

TEST_CASE("setlist de exemplo carrega com músicas, pistas e roteamento", "[F9.1]") {
    Setlist setlist;
    REQUIRE(SetlistLoader::loadFile(culto(), setlist).wasOk());
    CHECK(setlist.name == "Culto de domingo");
    REQUIRE(setlist.songs.size() == 2);

    const Song &primeira = setlist.songs[0];
    CHECK(primeira.key == "G");
    CHECK(primeira.mode == "major");
    CHECK(primeira.bpm == Catch::Approx(72.0));
    CHECK(primeira.routing == "roteamento-padrao.json");
    REQUIRE(primeira.tracks.size() == 1);
    CHECK(primeira.tracks[0].type == "firmware");
    CHECK(primeira.tracks[0].firmware == "snoop37");
    CHECK(primeira.tracks[0].slot == 4);

    CHECK(setlist.songs[1].mode == "minor");
    CHECK(setlist.songs[1].routing.isEmpty());
}

TEST_CASE("setlist gravado e recarregado é igual ao original", "[F9.1]") {
    Setlist original;
    REQUIRE(SetlistLoader::loadFile(culto(), original).wasOk());

    const auto temp = juce::File::createTempFile(".json");
    REQUIRE(SetlistLoader::saveFile(temp, original).wasOk());
    Setlist recarregado;
    REQUIRE(SetlistLoader::loadFile(temp, recarregado).wasOk());
    temp.deleteFile();

    CHECK(SetlistLoader::serialize(recarregado) == SetlistLoader::serialize(original));
    REQUIRE(recarregado.songs.size() == original.songs.size());
    CHECK(recarregado.songs[0].tracks[0].firmware == original.songs[0].tracks[0].firmware);
}

TEST_CASE("tônica aceita bemol e sustenido e rejeita o que não existe", "[F9.1]") {
    CHECK(SetlistLoader::pitchClass("C") == 0);
    CHECK(SetlistLoader::pitchClass("Bb") == 10);
    CHECK(SetlistLoader::pitchClass("A#") == 10);
    CHECK(SetlistLoader::pitchClass("G") == 7);
    CHECK(SetlistLoader::pitchClass("H") == -1);
    CHECK(SetlistLoader::pitchClass("") == -1);
}

TEST_CASE("setlist inválido é recusado com a mensagem do campo e out fica intacto", "[F9.1]") {
    struct Caso {
        const char *json;
        const char *trecho;
    };
    const std::vector<Caso> casos = {
        {R"({"schema":"cartucho.setlist/2","songs":[]})", "schema"},
        {R"({"schema":"cartucho.setlist/1","songs":[]})", "songs"},
        {R"({"schema":"cartucho.setlist/1","songs":[{"name":"x","key":"H","tracks":[]}]})", "key"},
        {R"({"schema":"cartucho.setlist/1","songs":[{"name":"x","key":"G","mode":"dorian","tracks":[]}]})",
         "mode"},
        {R"({"schema":"cartucho.setlist/1","songs":[{"name":"x","key":"G","bpm":500,"tracks":[]}]})", "bpm"},
        {R"({"schema":"cartucho.setlist/1","songs":[{"name":"x","key":"G","tracks":[{"slot":1,"type":"vst"}]}]})",
         "type"},
        {R"({"schema":"cartucho.setlist/1","songs":[{"key":"G","tracks":[]}]})", "name"},
    };
    for (const auto &caso : casos) {
        CAPTURE(caso.json);
        Setlist setlist;
        setlist.name = "antes";
        const auto r = SetlistLoader::parse(caso.json, setlist);
        CHECK(r.failed());
        CHECK(r.getErrorMessage().contains(caso.trecho));
        CHECK(setlist.name == "antes");
    }
}

TEST_CASE("setlist legada ignora pistas pads, SF2 e bateria", "[F9.1]") {
    const auto legacy =
        R"({"schema":"cartucho.setlist/1","name":"antiga","songs":[{"name":"x","key":"G","tracks":[{"slot":2,"type":"drums","kit":"inexistente"},{"slot":3,"type":"sf2","file":"p.sf2"},{"slot":4,"type":"pads","pack":"antigo"}]}]})";
    Setlist setlist;
    REQUIRE(SetlistLoader::parse(legacy, setlist).wasOk());
    REQUIRE(setlist.songs.size() == 1);
    CHECK(setlist.songs[0].tracks.empty());
    const auto saved = SetlistLoader::serialize(setlist);
    CHECK_FALSE(saved.contains("drums"));
    CHECK_FALSE(saved.contains("sf2"));
    CHECK_FALSE(saved.contains("pads"));
    CHECK_FALSE(saved.contains("kit"));
}
