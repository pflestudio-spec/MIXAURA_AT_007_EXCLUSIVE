#pragma once
// Biblioteca de presets de fabrica do Auto-Tune 007.
// Nomes em portugues. Presets de "Estilos" (Matue, Teto, WIU, Will) sao INSPIRADOS na estetica sonora percebida em gravacoes
// publicas associadas a esses artistas/estilos. NAO sao configuracoes oficiais,
// privadas ou exatas dos artistas.
//
// Logica dos valores (ver README):
//  - Retune: 0-3 ms = efeito eletronico evidente; 5-10 ms = firme (funk/trap);
//    15-35 ms = correcao musical; 45-60 ms = natural.
//  - Flex Tune alto preserva inflexoes intencionais; 0 = trava em todas as notas.
//  - Humanize alto deixa notas longas respirarem; baixo = notas "presas".
//  - Natural Vibrato: 50 = vibrato original, < 50 reduz, 0 remove (som "reto").
//  - Tracking: menor = deteccao mais exigente (menos falsos positivos em
//    respiracoes/ruido), maior = aceita vozes soprosas/roucas.
//  - Hard Tune forca retune 0, flex 0 e vibrato 0 no motor.
// A preservacao de formantes e intrinseca ao TD-PSOLA e vale para todos.
#include <array>

namespace mixaura {

struct PresetDef {
    const char* name;
    const char* category;
    float retuneMs, amount, flexTune, humanize, vibrato, tracking; // amount..tracking em %
    int mode; // 0 = Natural, 1 = Hard Tune
};

inline constexpr std::array<PresetDef, 16> kPresets { {
    { "Auto-Tune Natural",             "Correcao",  60.0f,  80.0f, 70.0f, 40.0f, 50.0f, 70.0f, 0 },
    { "Auto-Tune Voz Natural",         "Correcao",  50.0f,  85.0f, 75.0f, 50.0f, 60.0f, 75.0f, 0 },
    { "Auto-Tune Suave",               "Correcao",  35.0f,  90.0f, 55.0f, 30.0f, 50.0f, 70.0f, 0 },
    { "Auto-Tune Equilibrado",         "Correcao",  18.0f, 100.0f, 40.0f, 20.0f, 45.0f, 60.0f, 0 },
    { "Auto-Tune Vocal Profissional",  "Correcao",  25.0f,  95.0f, 50.0f, 35.0f, 55.0f, 65.0f, 0 },
    { "Auto-Tune Forte",               "Correcao",   6.0f, 100.0f, 15.0f,  5.0f, 35.0f, 50.0f, 0 },
    { "Auto-Tune Rapido",              "Correcao",   2.0f, 100.0f, 10.0f,  0.0f, 40.0f, 55.0f, 0 },
    { "Auto-Tune Melodico",            "Efeito",     4.0f, 100.0f, 12.0f,  8.0f, 25.0f, 50.0f, 0 },
    { "Auto-Tune Pesado",              "Efeito",     1.0f, 100.0f,  5.0f,  0.0f, 15.0f, 50.0f, 0 },
    { "Auto-Tune Trap Pesado",         "Efeito",     0.0f, 100.0f,  0.0f,  0.0f,  0.0f, 45.0f, 1 },
    { "Auto-Tune Funk",                "Efeito",     8.0f, 100.0f, 20.0f, 10.0f, 30.0f, 55.0f, 0 },
    { "Auto-Tune Funk Melodico",       "Efeito",    12.0f, 100.0f, 30.0f, 15.0f, 40.0f, 60.0f, 0 },
    { "Auto-Tune Matue",               "Estilos",    1.0f, 100.0f,  0.0f,  0.0f, 10.0f, 45.0f, 0 },
    { "Auto-Tune Teto",                "Estilos",    2.0f, 100.0f,  5.0f,  5.0f, 20.0f, 50.0f, 0 },
    { "Auto-Tune WIU",                 "Estilos",    4.0f, 100.0f, 15.0f, 10.0f, 30.0f, 55.0f, 0 },
    { "Auto-Tune Will",                "Estilos",   10.0f, 100.0f, 25.0f, 15.0f, 40.0f, 60.0f, 0 },
} };

} // namespace mixaura
