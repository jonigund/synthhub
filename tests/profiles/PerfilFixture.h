#pragma once
#include <atomic>
#include <string>
#include <vector>

#include <catch2/catch_test_macros.hpp>

#include "profiles/ProfileLoader.h"

// Auxiliares compartilhados pelos testes de perfis. Este arquivo é cabeçalho: o CMake só compila *.cpp.

// Contagem de alocações globais, definida em ProfileMapperTest.cpp (que substitui operator new).
extern std::atomic<bool> gContandoAlocacoes;
extern std::atomic<long> gAlocacoesContadas;

// Um controle no JSON: pads usam nota; faders e knobs têm modo absoluto; botões não têm modo.
inline std::string controle(const std::string &kind, int index) {
    const bool nota = kind == "pad";
    const bool comModo = kind == "fader" || kind == "knob";
    int numero = 0;
    if (kind == "pad")
        numero = 36 + index;
    else if (kind == "fader")
        numero = 20 + index;
    else if (kind == "knob")
        numero = 40 + index;
    else
        numero = 80 + index;
    std::string item = "{\"id\": \"" + kind + std::to_string(index) + "\", \"kind\": \"" + kind +
                       "\", \"index\": " + std::to_string(index) + ", \"msg\": \"" + (nota ? "note" : "cc") +
                       "\", \"channel\": 1, \"number\": " + std::to_string(numero);
    if (comModo)
        item += ", \"mode\": \"absolute\"";
    return item + "}";
}

// Lista de `quantidade` controles de um tipo, de índice 0 a quantidade-1.
inline std::vector<std::string> controles(const std::string &kind, int quantidade) {
    std::vector<std::string> itens;
    for (int i = 0; i < quantidade; ++i)
        itens.push_back(controle(kind, i));
    return itens;
}

inline std::vector<std::string> juntos(std::vector<std::string> a, const std::vector<std::string> &b) {
    a.insert(a.end(), b.begin(), b.end());
    return a;
}

// Perfil fictício com `teclas` teclas (faixa a partir da nota 48) e os controles dados.
inline cartucho::Profile perfil(int teclas, const std::vector<std::string> &itens) {
    std::string json = "{\"schema\": \"cartucho.profile/1\", \"id\": \"ficticio\", \"name\": \"Ficcional\", "
                       "\"match\": {\"portNameContains\": [\"Ficcional\"]}, "
                       "\"keys\": {\"count\": " +
                       std::to_string(teclas) + ", \"lowestNote\": 48, \"channel\": 1}, \"controls\": [";
    for (size_t i = 0; i < itens.size(); ++i) {
        if (i > 0)
            json += ", ";
        json += itens[i];
    }
    json += "], \"feedback\": null}";

    cartucho::Profile p;
    const auto r = cartucho::ProfileLoader::parse(juce::String(json.c_str()), p);
    REQUIRE(r.wasOk());
    return p;
}
