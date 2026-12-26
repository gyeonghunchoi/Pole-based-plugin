#pragma once

// Tunes that ship with the standalone app. All composers died more than a century ago; the note data was
// typed in for CEFilter, and the last one was written for it.
//
// A voice is a row of "notes/length" with the length in 16th notes: "C4+E4/2" is a chord, "-/4" a rest.
namespace cef
{

struct Riff
{
    const char *ko, *en;
    double bpm;
    const char* voices[3];
};

inline constexpr Riff riffs[] {
    { "그리그 : 산왕의 궁전에서", "Grieg: In the Hall of the Mountain King", 138.0,
      { "B2/2 C#3/2 D3/2 E3/2 F#3/2 D3/2 F#3/4 E#3/2 C#3/2 E#3/4 E3/2 C3/2 E3/4 "
        "B2/2 C#3/2 D3/2 E3/2 F#3/2 D3/2 F#3/2 B3/2 A3/2 F#3/2 D3/2 F#3/2 A3/8" } },

    { "바흐 : 토카타 D단조", "Bach: Toccata in D minor", 66.0,
      { "A5/.5 G5/.5 A5/6 -/1 G5/.5 F5/.5 E5/.5 D5/.5 C#5/1 D5/4 -/2 "
        "A4/.5 G4/.5 A4/5 -/1 E4/1 F4/1 C#4/1 D4/4 -/2 "
        "A3/.5 G3/.5 A3/6 -/1 G3/.5 F3/.5 E3/.5 D3/.5 C#3/1 D3/6 -/4",
        "A4/.5 G4/.5 A4/6 -/1 G4/.5 F4/.5 E4/.5 D4/.5 C#4/1 D4/4 -/2 "
        "A3/.5 G3/.5 A3/5 -/1 E3/1 F3/1 C#3/1 D3/4 -/2 "
        "A2/.5 G2/.5 A2/6 -/1 G2/.5 F2/.5 E2/.5 D2/.5 C#2/1 D2/6 -/4" } },

    { "베토벤 : 운명 교향곡", "Beethoven: Symphony No. 5", 108.0,
      { "-/2 G4/2 G4/2 G4/2 Eb4/16 -/2 F4/2 F4/2 F4/2 D4/16 "
        "-/2 G4/2 G4/2 G4/2 Eb4/24 -/2 G4/2 G4/2 G4/2 D4/24",
        "-/2 G3/2 G3/2 G3/2 Eb3/16 -/2 F3/2 F3/2 F3/2 D3/16 "
        "-/10 Ab4/2 Ab4/2 Ab4/2 G4/16 -/10 Ab4/2 Ab4/2 Ab4/2 G4/16",
        "-/48 -/18 Eb5/2 Eb5/2 Eb5/2 C5/8 -/18 F5/2 F5/2 F5/2 D5/8" } },

    { "베토벤 : 엘리제를 위하여", "Beethoven: Für Elise", 72.0,
      { "E5/1 D#5/1 E5/1 D#5/1 E5/1 B4/1 D5/1 C5/1 A4/2 -/1 C4/1 E4/1 A4/1 B4/2 -/1 E4/1 G#4/1 B4/1 C5/2 -/1 E4/1 "
        "E5/1 D#5/1 E5/1 D#5/1 E5/1 B4/1 D5/1 C5/1 A4/2 -/1 C4/1 E4/1 A4/1 B4/2 -/1 E4/1 C5/1 B4/1 A4/4",
        "-/8 A2/1 E3/1 A3/1 -/3 E2/1 E3/1 G#3/1 -/3 A2/1 E3/1 A3/1 -/3 -/6 "
        "A2/1 E3/1 A3/1 -/3 E2/1 E3/1 G#3/1 -/3 A2/1 E3/1 A3/1 -/1" } },

    { "모차르트 : 터키 행진곡", "Mozart: Rondo alla Turca", 126.0,
      { "B4/1 A4/1 G#4/1 A4/1 C5/2 -/2 D5/1 C5/1 B4/1 C5/1 E5/2 -/2 F5/1 E5/1 D#5/1 E5/1 "
        "B5/1 A5/1 G#5/1 A5/1 B5/1 A5/1 G#5/1 A5/1 C6/4 A5/2 C6/2 "
        "B5/2 A5/2 G5/2 A5/2 B5/2 A5/2 G5/2 A5/2 B5/2 A5/2 G5/2 F#5/2 E5/4",
        "-/4 A3/2 C4+E4/2 C4+E4/2 C4+E4/2 A3/2 C4+E4/2 C4+E4/2 C4+E4/2 A3/2 C4+E4/2 A3/2 C4+E4/2 A3/2 C4+E4/2 C4+E4/2 C4+E4/2 "
        "E3/2 B3+E4/2 B3+E4/2 B3+E4/2 E3/2 B3+E4/2 B3+E4/2 B3+E4/2 E3/2 B3+E4/2 B2/2 B3/2 E3/4" } },

    { "파헬벨 : 캐논", "Pachelbel: Canon in D", 76.0,
      { "D2+D3/4 A2/4 B2/4 F#2/4 G2/4 D2/4 G2/4 A2/4 D2+D3/4 A2/4 B2/4 F#2/4 G2/4 D2/4 G2/4 A2/4 "
        "D2+D3/4 A2/4 B2/4 F#2/4 G2/4 D2/4 G2/4 A2/4",
        "F#5/4 E5/4 D5/4 C#5/4 B4/4 A4/4 B4/4 C#5/4 D5/4 C#5/4 B4/4 A4/4 G4/4 F#4/4 G4/4 E4/4 "
        "F#5/4 E5/4 D5/4 C#5/4 B4/4 A4/4 B4/4 C#5/4",
        "-/32 F#5/4 E5/4 D5/4 C#5/4 B4/4 A4/4 B4/4 C#5/4 D5/4 C#5/4 B4/4 A4/4 G4/4 F#4/4 G4/4 E4/4" } },

    { "바흐 : 평균율 프렐류드 C장조", "Bach: Prelude in C major", 72.0,
      { "C4/1 E4/1 G4/1 C5/1 E5/1 G4/1 C5/1 E5/1 C4/1 E4/1 G4/1 C5/1 E5/1 G4/1 C5/1 E5/1 "
        "C4/1 D4/1 A4/1 D5/1 F5/1 A4/1 D5/1 F5/1 C4/1 D4/1 A4/1 D5/1 F5/1 A4/1 D5/1 F5/1 "
        "B3/1 D4/1 G4/1 D5/1 F5/1 G4/1 D5/1 F5/1 B3/1 D4/1 G4/1 D5/1 F5/1 G4/1 D5/1 F5/1 "
        "C4/1 E4/1 G4/1 C5/1 E5/1 G4/1 C5/1 E5/1 C4/1 E4/1 G4/1 C5/1 E5/1 G4/1 C5/1 E5/1 "
        "C4/1 E4/1 A4/1 E5/1 A5/1 A4/1 E5/1 A5/1 C4/1 E4/1 A4/1 E5/1 A5/1 A4/1 E5/1 A5/1 "
        "C4/1 D4/1 F#4/1 A4/1 D5/1 F#4/1 A4/1 D5/1 C4/1 D4/1 F#4/1 A4/1 D5/1 F#4/1 A4/1 D5/1 "
        "B3/1 D4/1 G4/1 D5/1 G5/1 G4/1 D5/1 G5/1 B3/1 D4/1 G4/1 D5/1 G5/1 G4/1 D5/1 G5/1 "
        "B3/1 C4/1 E4/1 G4/1 C5/1 E4/1 G4/1 C5/1 B3/1 C4/1 E4/1 G4/1 C5/1 E4/1 G4/1 C5/1" } },

    { "림스키코르사코프 : 왕벌의 비행", "Rimsky-Korsakov: Flight of the Bumblebee", 150.0,
      { "E6/1 D#6/1 D6/1 C#6/1 D6/1 C#6/1 C6/1 B5/1 C6/1 B5/1 Bb5/1 A5/1 G#5/1 G5/1 F#5/1 F5/1 "
        "E5/1 D#5/1 D5/1 C#5/1 D5/1 C#5/1 C5/1 B4/1 C5/1 B4/1 Bb4/1 A4/1 G#4/1 G4/1 F#4/1 F4/1 "
        "E4/1 D#4/1 D4/1 C#4/1 D4/1 C#4/1 C4/1 B3/1 E4/1 D#4/1 D4/1 C#4/1 D4/1 C#4/1 C4/1 B3/1 "
        "E4/1 D#4/1 D4/1 C#4/1 C4/1 F4/1 E4/1 D#4/1 E4/1 D#4/1 D4/1 C#4/1 C4/1 C#4/1 D4/1 D#4/1" } },

    { "애시드 베이스 (CEFilter 자작)", "Acid bass (made for CEFilter)", 128.0,
      { "A1/1 A2/1 A1/1 C2/1 -/1 A1/1 G2/1 A1/1 E2/1 -/1 A1/1 A2/1 Bb1/1 -/1 A1/1 G1/1 "
        "A1/1 A2/1 A1/1 C3/1 -/1 A1/1 G2/1 A1/1 E2/1 D2/1 -/1 A1/1 Bb2/1 A2/1 -/1 E2/1" } }
};

} // namespace cef
