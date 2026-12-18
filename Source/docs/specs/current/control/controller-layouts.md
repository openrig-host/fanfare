# Controller layouts, templates and drawbars

[Current internal contracts](../README.md) · Observed on `ba11528`

What Fanfare knows about the physical controls on a KeyLab or nanoKONTROL, and where choosing those controls affects the running app.

## Owners and callers

`ControllerTemplateLibrary` provides reusable layouts. The profile editor copies a template into a working list. The singleton `ControllerProfile` publishes the chosen names and CC numbers plus an optional nine-drawbar row. Stage Setup owns the physical MIDI port and role assignments.

## Observed contract

- The template library starts with embedded entries, then reads drop-in JSON from the user data directory and beside the executable. Drop-ins replace entries with the same template ID. The library includes separate hardware modes, such as KeyLab Generic MIDI and nanoKONTROL2 factory CC mode. A model and its MIDI mode both matter when matching a template’s numbers to the hardware. [Template precedence](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/ControllerTemplateLibrary.h#L191) · [KeyLab Generic MIDI](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Resources/controller_templates/arturia-keylab-generic-mode.json#L3) · [nanoKONTROL2 CC mode](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Resources/controller_templates/korg-nanokontrol2.json#L3)
- Choosing a template fills the profile editor’s working controls and pending drawbar row. Learn here edits the CC number of a named profile control. Save applies the working layout to the singleton before attempting to persist `controller_profile.json`, so a failed disk write can leave the layout changed for this session. [Profile storage](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/ControllerProfile.h#L28) · [Editor template selection](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/ControllerProfile.h#L625) · [Profile Learn](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/ControllerProfile.h#L536) · [Profile Save](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/ControllerProfile.h#L389)
- The mapping editor uses the layout to describe controls. The B3 processor polls the optional drawbar row through atomics and a revision counter in Auto mode. Strip parameter mappings use their own targets and live assignments. Changing the displayed layout can therefore change names and the B3 Auto row while leaving an existing strip assignment in place. [Mapping labels](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/CCMappingComponent.h#L994) · [B3 Auto drawbar row](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/Synth/B3/B3OrganProcessor.h#L638) · [Strip parameter map](https://github.com/openrig-host/fanfare/blob/ba115287d23f9eddc8fbcab437d8e9a3d086f681/Source/RackSlot.h#L2191)

## When changing this area

Use the template for hardware control labels and the profile for the selected layout. Follow Stage Setup for device and role identity, and follow the strip or app-wide store when changing what a gesture triggers. Preserve the lock-free publication path to the B3 processor.

## Verification

Try profile selection for a KeyLab and nanoKONTROL2 alongside one- and two-keyboard Stage Setups. Verify physical input routing, mapping names, the B3 Auto drawbar row and an existing strip assignment separately. Exercise a template with no drawbar row, a duplicate template ID and a failed profile save.

## Related contracts

[Stage Setup](../control/stage-setup.md) · [Strip MIDI assignments](../control/strip-midi-assignments.md) · [MIDI ingress](../control/midi-ingress.md) · [Generated assets](../platform/generated-assets.md)
