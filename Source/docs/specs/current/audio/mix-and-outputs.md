# Mixer levels, buses and hardware outputs

[Current internal contracts](../README.md) · Includes the Phase 1C output and Phase 3 IEM base changes

Which code owns strip loudness and routing, and which point in the signal path the recorder, meters and outputs see.

## Owners and callers

`RackSlot` owns strip state and sends. `FanfareEngine::processAudio` combines strips, groups, aux returns and master effects. Desktop controls, strip MIDI CCs and Tablet HUD commands can mutate mix state through different paths.

## Observed contract

- FOH base, IEM base and IEM trim are distinct strip values. The IEM base is scaled by the trim for mixing. The legacy remote IEM fader changes trim and its `iemLevel` readout represents scaled trim. [Strip setters](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RackSlot.h#L1578) · [Strip CC controls](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RackSlot.h#L2581) · [Remote fader](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L1330) · [Remote readout](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Web/OpenRigWebServer.cpp#L2026)
- Groups are downstream strip targets and aux returns are separate processors. Solo gates the bus mix using the routing relationships. Hardware direct outputs have their own later path. [Groups and solo](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.h#L626) · [Direct outs](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.h#L1143)
- Fader linking is implemented by the desktop slider callbacks. The independently targeted FOH and IEM branches of the main slider write one base. Its default branch and the dedicated IEM slider can also write the other base when linking is enabled. Strip MIDI writes one matching base at a time. The learned IEM CC and the Tablet `iemBase` command use the same strip setter for the independent IEM base. Both preserve FOH base and IEM trim even when desktop fader linking is enabled. The legacy Tablet `iem` command writes trim and `set_slot_mute` changes bus enable for the named mix. [Desktop linking](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RackSlotComponent.cpp#L646) · [MIDI faders](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RackSlot.h#L2594) · [Learned IEM CC](../../../../RackSlot.h#L2602) · [Tablet mix commands](../../../../Web/OpenRigWebServer.cpp#L1343)
- Click and backing cues are added before master processing. Limiting and its peaks are computed before the recording tap. Audition can add signal after that tap and its limiter. Hardware output is later still. [Cue routing](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.h#L949) · [Master limiter and tap](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.h#L1089) · [Hardware output](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.h#L1117)
- The audio callback supplies the buffer positions the engine can write. Either, both or neither member of a configured FOH or IEM pair can be present. The engine reads each configured offset once per block and writes each available member its matching left or right bus samples. Mixer meters report the bus before it reaches the device outputs. [Device callback](../../../../MainComponent.cpp#L900) · [Hardware output routing](../../../../FanfareEngine.h#L1126)

## When changing this area

Name the actual value or destination at the entry point. Audit desktop, MIDI, tablet, save and recall when the meaning of a mixer control changes. Route new audio through the existing mix stage deliberately and state whether the tap, meters and direct outs should see it.

## Verification

Use two controlled input levels and assert FOH and IEM output samples through group, solo, direct and cue cases as relevant. Test audition and capture as separate signals. Compare serial and parallel paths when changing routing. `selftest --offline-render` checks the device buffer samples and bus meters with complete, partial and missing output pairs. Verify physical connector numbering separately on the target driver. [Device-buffer checks](../../../../../tools/selftest.cpp#L1253)

## Related contracts

[Real-time render loop](../audio/render-loop.md) · [Strip processing](strip-processing.md) · [Strip MIDI assignments](../control/strip-midi-assignments.md) · [Recording and audition](../audio/recording.md) · [Click and clock](../media/click-and-clock.md) · [Song files](../song/documents.md)
