# C5. Audience and headphone mix controls

**Status** Draft proposal · [Control spec index](README.md) · [Roadmap](../../architecture/roadmap.md) · [Live sound terms](../../architecture/terms.md) · [Current contract](../current/audio/mix-and-outputs.md)

## In a show or rehearsal

The band asks for more keyboard in their headphones while the audience mix sounds right. You should be able to change the keyboard's monitor level without changing what the audience hears. Fanfare also has IEM trim, an extra adjustment applied to that monitor level. The fader and trim should keep their separate meanings on the desktop, hardware controller, and tablet. The older tablet operation stays usable as a trim control during migration.

## Current behavior and migration starting point

[Mixer outputs](../current/audio/mix-and-outputs.md) records how desktop linking, strip Learn and the legacy tablet fields actually affect mix values. The independent FOH and IEM base setters are shared by learned strip CCs and Tablet `foh` and `iemBase`. The desktop linked move uses a single strip operation to set both bases, and the file loader uses it to restore older single-level data. The existing Tablet trim and bus-enable commands retain their meanings. Consider file round trips separately in S3. [Tablet wire contract](../current/control/tablet-hud.md)

## Proposed rules

- FOH base level, IEM base level, IEM trim, bus enable, strip mute, solo and master level are distinct controls. Use explicit internal names and preserve their scaling and target in desktop, MIDI and remote. IEM trim multiplies IEM base level for that strip. An IEM base fader change MUST leave trim as it was. Strip mute and bus enable MUST retain their own documented effects, including any soft drain needed for held notes.
- Fader linking MUST be a declared operation or mode. When active it defines how a move changes both bases. A caller executing a single independent mix action MUST get the same outcome regardless of source. During migration characterize old UI-link and MIDI behavior before bringing the adapters into agreement.
- FOH and IEM remain independent output mixes. Preserve direct-out and subgroup routing, aux sends, record tap and limiter or meter semantics while harmonizing how these actions are addressed. Absolute controllers may need a pickup policy to avoid jumping a recalled value when a physical fader moves. Start by measuring current behavior and make pickup an explicit option if adopted. Relative encoders and motor faders have different hardware requirements. [Mix controls](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RackSlot.h#L1578), [audio buses](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/FanfareEngine.h#L949)

[C2 defines the action and target contract](c2-actions-bindings-and-targets.md). This spec defines the value, destination and effect of each mix operation.

**Open decisions** [D1 live mix lifetime and shared fader targets](../../architecture/decisions.md#d1-what-should-a-physical-fader-follow)

## Proposed acceptance examples

| Given | Action | Expected result |
| --- | --- | --- |
| A strip has independent FOH and IEM with IEM trim 0.80. | Set IEM base to 0.40 from desktop, a binding and the new remote base operation. Then exercise the old remote trim control. | Each base operation changes only IEM base. The legacy remote control still changes trim. [S3](../song/s3-song-save-and-schema.md) preserves all three values. |

## Related specs

[C2 What a button or fader controls](c2-actions-bindings-and-targets.md) · [S3 What Save Song keeps](../song/s3-song-save-and-schema.md) · [S4 Switching between sections of a song](../song/s4-snapshot-recall.md) · [P4 Metronome, count-in, and who hears them](../song/p4-click-cue-count-in-and-timing.md)
