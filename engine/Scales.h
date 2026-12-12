#pragma once
// MixAura AudioLab - Auto-Tune 007
// Escalas e campo cromatico de 12 notas. Bit i = semitom i acima da tonica.
#include <cstdint>
#include <initializer_list>

namespace mixaura {

enum class ScaleType : int {
    Chromatic = 0, Major, NaturalMinor, HarmonicMinor, MelodicMinor,
    Dorian, Phrygian, Lydian, Mixolydian, Locrian,
    MajorPentatonic, MinorPentatonic, Blues, NumScales
};

inline const char* const kNoteNames[12] = {
    "C", "C#/Db", "D", "D#/Eb", "E", "F", "F#/Gb", "G", "G#/Ab", "A", "A#/Bb", "B"
};

inline const char* const kScaleNames[(int) ScaleType::NumScales] = {
    "Chromatic (12 notes)", "Major", "Minor (Natural)", "Harmonic Minor", "Melodic Minor",
    "Dorian", "Phrygian", "Lydian", "Mixolydian", "Locrian",
    "Major Pentatonic", "Minor Pentatonic", "Blues"
};

constexpr uint16_t makeMask(std::initializer_list<int> steps) {
    uint16_t m = 0;
    for (int s : steps) m = (uint16_t) (m | (1u << s));
    return m;
}

inline uint16_t scaleIntervals(ScaleType s) {
    switch (s) {
        case ScaleType::Chromatic:       return 0x0FFF;
        case ScaleType::Major:           return makeMask({0, 2, 4, 5, 7, 9, 11});
        case ScaleType::NaturalMinor:    return makeMask({0, 2, 3, 5, 7, 8, 10});
        case ScaleType::HarmonicMinor:   return makeMask({0, 2, 3, 5, 7, 8, 11});
        case ScaleType::MelodicMinor:    return makeMask({0, 2, 3, 5, 7, 9, 11});
        case ScaleType::Dorian:          return makeMask({0, 2, 3, 5, 7, 9, 10});
        case ScaleType::Phrygian:        return makeMask({0, 1, 3, 5, 7, 8, 10});
        case ScaleType::Lydian:          return makeMask({0, 2, 4, 6, 7, 9, 11});
        case ScaleType::Mixolydian:      return makeMask({0, 2, 4, 5, 7, 9, 10});
        case ScaleType::Locrian:         return makeMask({0, 1, 3, 5, 6, 8, 10});
        case ScaleType::MajorPentatonic: return makeMask({0, 2, 4, 7, 9});
        case ScaleType::MinorPentatonic: return makeMask({0, 3, 5, 7, 10});
        case ScaleType::Blues:           return makeMask({0, 3, 5, 6, 7, 10});
        default:                         return 0x0FFF;
    }
}

// Converte intervalos relativos para classes de nota absolutas (C=bit0 ... B=bit11).
inline uint16_t rotateToKey(uint16_t intervals, int key) {
    key = ((key % 12) + 12) % 12;
    const uint32_t m = intervals & 0x0FFFu;
    return (uint16_t) (((m << key) | (m >> (12 - key))) & 0x0FFFu);
}

// Notas permitidas = escala na tonalidade AND notas habilitadas individualmente.
inline uint16_t allowedNotes(int key, ScaleType scale, uint16_t enabledNotes) {
    return (uint16_t) (rotateToKey(scaleIntervals(scale), key) & enabledNotes & 0x0FFFu);
}

inline bool isAllowed(uint16_t mask, int midiNote) {
    return (mask >> (((midiNote % 12) + 12) % 12)) & 1u;
}

} // namespace mixaura
