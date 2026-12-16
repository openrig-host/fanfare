#pragma once

#include <JuceHeader.h>
#include <array>
#include "SoundEntry.h"

namespace Fanfare::Sounds {

struct CuratedPick {
  EngineKind engine;
  SoundCategory category;
  const char *matchName;
  const char *fmProvenance; // optional filter for Poloshirt FM
  const char *note;
};

// Hand-picked stage-ready defaults in musical order per category.
inline const std::vector<CuratedPick> &curatedPicks() {
  static const std::vector<CuratedPick> kPicks = {
      // --- Piano ---
      {EngineKind::Quadra, SoundCategory::Piano, "Fanfare Grand (Chateau Piano)", "",
       "Warm concert grand, ready for FOH out of the box"},
      {EngineKind::Quadra, SoundCategory::Piano, "Yamaha C5 Grand", "",
       "6-layer Salamander C5 grand with crisp pop cut"},
      {EngineKind::Quadra, SoundCategory::Piano, "Don't Stop Believing - 2 Pianos + Chorus", "",
       "Layered arena rock pianos with wide stereo chorus"},
      {EngineKind::Quadra, SoundCategory::Piano, "80s Power Ballad Piano & Pad", "",
       "Grand piano floating over a lush analog pad"},
      {EngineKind::Quadra, SoundCategory::Piano, "Dreamy Ambient Grand", "",
       "Soft expressive grand with spacious hall tail"},
      {EngineKind::Quadra, SoundCategory::Piano, "Gospel Piano & B3", "",
       "Full-bodied piano paired with warm drawbar organ"},
      {EngineKind::Poloshirt, SoundCategory::Piano, "E.GRAND 1", "DX7",
       "Classic 1980s CP-style electric grand"},
      {EngineKind::Poloshirt, SoundCategory::Piano, "HARPSICH 1", "DX7",
       "Crisp FM harpsichord for baroque or pop hooks"},

      // --- Electric Piano & Clav ---
      {EngineKind::HotelBar, SoundCategory::ElectricPiano, "Mark I Stage", "",
       "Physical-modeling 73 Rhodes with natural bark"},
      {EngineKind::HotelBar, SoundCategory::ElectricPiano, "Mark II Ballad", "",
       "Silky bell-like Rhodes with warm stereo chorus"},
      {EngineKind::HotelBar, SoundCategory::ElectricPiano, "Suitcase Trem", "",
       "Classic stereo auto-panning Suitcase Rhodes"},
      {EngineKind::HotelBar, SoundCategory::ElectricPiano, "Bark City", "",
       "Hard-driven funk Rhodes that bites when you dig in"},
      {EngineKind::HotelBar, SoundCategory::ElectricPiano, "Wurli Clean", "",
       "Warm Room 200A Wurlitzer reed piano"},
      {EngineKind::HotelBar, SoundCategory::ElectricPiano, "Wurli Bark", "",
       "Gritty rock Wurlitzer for Supertramp & classic rock"},
      {EngineKind::HotelBar, SoundCategory::ElectricPiano, "Wurli Tremolo", "",
       "200A Wurlitzer with classic pulsing vibrato"},
      {EngineKind::Poloshirt, SoundCategory::ElectricPiano, "E.PIANO 1", "DX7",
       "The unmistakable 1983 DX7 ballad electric piano"},
      {EngineKind::Quadra, SoundCategory::ElectricPiano, "Amped Rhodes", "",
       "Sampled jRhodes3d through warm amp warmth"},
      {EngineKind::Quadra, SoundCategory::ElectricPiano, "Stage Clavinet", "",
       "Punchy funk clavinet for Stevie & soul grooves"},
      {EngineKind::Poloshirt, SoundCategory::ElectricPiano, "Clav 1", "DX100",
       "Snappy 4-op FM clavinet"},

      // --- Organ ---
      {EngineKind::DooB, SoundCategory::Organ, "vibe coda", "",
       "Signature gigging B3 drawbar registration + Leslie"},
      {EngineKind::DooB, SoundCategory::Organ, "Green Onions", "",
       "Booker T. style gritty 888000000 soul organ"},
      {EngineKind::DooB, SoundCategory::Organ, "Whiter Shade", "",
       "Lush Procol Harum cathedral-rock B3 registration"},
      {EngineKind::DooB, SoundCategory::Organ, "Jimmy Jazz 888000000", "",
       "Classic jazz trio percussion B3"},
      {EngineKind::DooB, SoundCategory::Organ, "Full Gospel 888888888", "",
       "All nine drawbars pulled out wide"},
      {EngineKind::DooB, SoundCategory::Organ, "Highway Star Grit", "",
       "Overdriven Deep Purple / Jon Lord rock organ"},
      {EngineKind::DooB, SoundCategory::Organ, "Gimme Some Lovin'", "",
       "Punchy 60s R&B Hammond growl"},
      {EngineKind::DooB, SoundCategory::Organ, "Midnight Ballad", "",
       "Soft warm slow-Leslie ballad bed"},
      {EngineKind::Quadra, SoundCategory::Organ, "Grand Cathedral Pipe Organ", "",
       "Full sampled pipe organ for big church or rock intros"},
      {EngineKind::Quadra, SoundCategory::Organ, "Oktoberfest: Tuba and Accordions", "",
       "Split left-hand tuba + right-hand accordion"},
      {EngineKind::Poloshirt, SoundCategory::Organ, "E.ORGAN 1", "DX7",
       "Bright 80s FM combo organ"},

      // --- Strings & Orchestra ---
      {EngineKind::Quadra, SoundCategory::StringsOrchestra, "String Orchestra - 4 pt", "",
       "Full 4-part sampled string ensemble"},
      {EngineKind::Quadra, SoundCategory::StringsOrchestra, "Chamber Strings & Harp", "",
       "Intimate strings layered with concert harp"},
      {EngineKind::Quadra, SoundCategory::StringsOrchestra, "Spiccato Action Strings", "",
       "Short rhythmic bow strokes for driving arrangements"},
      {EngineKind::Quadra, SoundCategory::StringsOrchestra, "Bombastic Orchestra", "",
       "Big orchestral Tutti hit for dramatic intros"},
      {EngineKind::Quadra, SoundCategory::StringsOrchestra, "Cinematic Epic Trailer", "",
       "Wide orchestral brass, strings & low percussion"},
      {EngineKind::Quadra, SoundCategory::StringsOrchestra, "Celestial Choir & Strings", "",
       "Lush choir voices blended with orchestral strings"},
      {EngineKind::Hairspray, SoundCategory::StringsOrchestra, "Juno-106 Strings A11", "",
       "Iconic lush analog BBD-chorused synth strings"},
      {EngineKind::Poloshirt, SoundCategory::StringsOrchestra, "Strings 1", "DX100",
       "Bright 80s FM string pad"},

      // --- Brass & Winds ---
      {EngineKind::Quadra, SoundCategory::BrassWinds, "Call Me Al: Octave Horns", "",
       "Punchy layered pop horn section in octaves"},
      {EngineKind::Quadra, SoundCategory::BrassWinds, "Huge Pop Brass", "",
       "Fat multi-part horn stabs for funk and Motown"},
      {EngineKind::Quadra, SoundCategory::BrassWinds, "Big Band Horn Section", "",
       "Tight swing & jazz brass ensemble"},
      {EngineKind::Quadra, SoundCategory::BrassWinds, "Woodwind Section", "",
       "Warm orchestral woodwinds"},
      {EngineKind::Quadra, SoundCategory::BrassWinds, "Noir Jazz Trumpet & Vibes", "",
       "Smoky jazz trumpet paired with vibraphone"},
      {EngineKind::Hairspray, SoundCategory::BrassWinds, "Jump 1984 Brass", "",
       "The unmistakable OB-Xa arena rock synth brass"},
      {EngineKind::Hairspray, SoundCategory::BrassWinds, "Juno-60 Poly Brass", "",
       "Warm punchy analog poly brass"},
      {EngineKind::Poloshirt, SoundCategory::BrassWinds, "Brass 1", "DX100",
       "Classic snappy 4-op FM brass"},

      // --- Pads ---
      {EngineKind::Quadra, SoundCategory::Pads, "Fantasia Quadra Pad", "",
       "Lush 4-part Fantasia pad with Sweep, octave Warm Pad, strings & delayed bell"},
      {EngineKind::Quadra, SoundCategory::Pads, "Fanfare Pad", "",
       "Warm, wide stage pad that sits cleanly behind vocals"},
      {EngineKind::Quadra, SoundCategory::Pads, "Blade Runner Analog Pad", "",
       "Sweeping cinematic synth pad"},
      {EngineKind::Hairspray, SoundCategory::Pads, "Blade Runner CS-80", "",
       "Expressive velocity-swept Vangelis analog brass pad"},
      {EngineKind::Hairspray, SoundCategory::Pads, "Warm PWM Pad", "",
       "Thick Juno-style pulse-width modulation bed"},
      {EngineKind::Hairspray, SoundCategory::Pads, "90s Ballad Bell-Pad", "",
       "Lush pop ballad pad with crystalline top end"},
      {EngineKind::Hairspray, SoundCategory::Pads, "Angel Choir Shimmer", "",
       "Airy ethereal pad for worship or ambient intros"},
      {EngineKind::Hairspray, SoundCategory::Pads, "Cathedral Pad", "",
       "Deep reverberant analog pad"},

      // --- Synth Leads & Bass ---
      {EngineKind::Poloshirt, SoundCategory::LeadsBass, "Harmosolo", "DX100",
       "1985 DX100/DX21 cult-classic singing FM lead"},
      {EngineKind::Hairspray, SoundCategory::LeadsBass, "Take On Me Riff", "",
       "Bright 80s synthpop hook lead"},
      {EngineKind::Hairspray, SoundCategory::LeadsBass, "Final Countdown", "",
       "Massive anthem poly-brass lead"},
      {EngineKind::Hairspray, SoundCategory::LeadsBass, "Axel F Lead", "",
       "Punchy detuned 80s movie-theme synth"},
      {EngineKind::Hairspray, SoundCategory::LeadsBass, "Prog Rock Moog Lead", "",
       "Fat resonant mono-style solo lead"},
      {EngineKind::Hairspray, SoundCategory::LeadsBass, "Lyle Singing Lead", "",
       "Smooth jazz-fusion singing synth lead"},
      {EngineKind::Poloshirt, SoundCategory::LeadsBass, "LatelyBass", "TX81Z",
       "Legendary late-80s / 90s house & pop FM slap bass"},
      {EngineKind::Poloshirt, SoundCategory::LeadsBass, "BASS 1", "DX7",
       "Classic DX7 punchy synth bass"},
      {EngineKind::Hairspray, SoundCategory::LeadsBass, "Sub-Zero 808 Bass", "",
       "Deep sub-heavy modern bass"},
      {EngineKind::Hairspray, SoundCategory::LeadsBass, "Dark Bass", "",
       "Warm analog low-end synth bass"},
      {EngineKind::Quadra, SoundCategory::LeadsBass, "1986 Pop Split: Lately Bass + FM EP & Brass", "",
       "Ready-to-gig split: bass left hand, FM EP & brass right"},

      // --- Bells & Mallets ---
      {EngineKind::Poloshirt, SoundCategory::BellsMallets, "TUB BELLS", "DX7",
       "Classic shimmering DX7 tubular bells"},
      {EngineKind::Poloshirt, SoundCategory::BellsMallets, "BELLS", "DX7",
       "Pure crystalline FM bells"},
      {EngineKind::Poloshirt, SoundCategory::BellsMallets, "Marimba", "DX100",
       "Woody 4-op FM marimba"},
      {EngineKind::Poloshirt, SoundCategory::BellsMallets, "Vibe", "DX100",
       "Smooth shimmering FM vibraphone"},
      {EngineKind::Hairspray, SoundCategory::BellsMallets, "Synth Marimba", "",
       "Punchy analog mallet pluck"},
      {EngineKind::Hairspray, SoundCategory::BellsMallets, "80s Tine Keys", "",
       "Bell-like electric tine shimmer"},
      {EngineKind::Hairspray, SoundCategory::BellsMallets, "Gamelan Pluck", "",
       "Metallic wavetable percussion bell"},

      // --- Guitars & Plucks ---
      {EngineKind::Quadra, SoundCategory::GuitarsPlucks, "Nashville Stereo Guitars", "",
       "Wide strummed & picked acoustic guitars"},
      {EngineKind::Quadra, SoundCategory::GuitarsPlucks, "Classic Rock Arena Strat", "",
       "Sampled electric guitar with rock amp bite"},
      {EngineKind::Quadra, SoundCategory::GuitarsPlucks, "Glorious El Guitar", "",
       "Singing lead electric guitar layer"},
      {EngineKind::Poloshirt, SoundCategory::GuitarsPlucks, "CLAS.GUIT", "DX7",
       "Classic nylon-string FM acoustic guitar"},
      {EngineKind::Poloshirt, SoundCategory::GuitarsPlucks, "FOLK GUIT", "DX7",
       "Bright steel-string FM guitar"},
      {EngineKind::Poloshirt, SoundCategory::GuitarsPlucks, "BANJO", "DX7",
       "Twangy FM banjo"},

      // --- FX & Atmospheres ---
      {EngineKind::Hairspray, SoundCategory::FxAtmospheres, "PPG Ice Sweeper", "",
       "Glassy wavetable sweep for transitions"},
      {EngineKind::Hairspray, SoundCategory::FxAtmospheres, "80s VHS Nostalgia", "",
       "Lo-fi tape-drifted retro atmosphere"},
      {EngineKind::Hairspray, SoundCategory::FxAtmospheres, "Wavestation Horizon", "",
       "Evolving hybrid digital texture"},
      {EngineKind::Poloshirt, SoundCategory::FxAtmospheres, "LOG DRUM", "DX7",
       "Percussive hollow FM wood drum"},
      {EngineKind::Poloshirt, SoundCategory::FxAtmospheres, "COW BELL", "DX7",
       "Classic 80s FM percussion cowbell"},
  };
  return kPicks;
}

inline int findCuratedIndex(const SoundEntry &entry) {
  const auto &picks = curatedPicks();
  for (size_t i = 0; i < picks.size(); ++i) {
    const auto &p = picks[i];
    if (p.engine != entry.engine)
      continue;
    if (!entry.presetName.equalsIgnoreCase(p.matchName))
      continue;
    if (p.fmProvenance[0] != '\0' && !entry.fmProvenance.equalsIgnoreCase(p.fmProvenance))
      continue;
    return static_cast<int>(i);
  }
  return -1;
}

} // namespace Fanfare::Sounds
