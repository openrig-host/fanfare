# Control specs

These specs explain what happens when you connect a controller, choose an assignment, or adjust sound during a performance. Each starts with an example you can review without knowing the MIDI or audio details.

The numbered specs are proposals. Each describes the current behavior it starts from, changes it would make, and examples to check after those changes are adopted. For Stage Setup, MIDI dispatch, strip assignments and Tablet HUD behavior as implemented on trunk, start with the [current internal contracts](../current/README.md#find-the-contract).

[Software manual](../../README.md) · [Live sound terms](../../architecture/terms.md) · [Open decisions](../../architecture/decisions.md) · [Architecture roadmap](../../architecture/roadmap.md)

- [C1. Which keyboard or controller does each job](c1-device-roles-and-layouts.md)
- [C2. What a button or fader controls](c2-actions-bindings-and-targets.md)
- [C3. Which assignment wins when you use a control](c3-resolve-before-dispatch.md)
- [C4. Keeping controls responsive and existing assignments working](c4-execution-boundary-and-compatibility.md)
- [C5. Audience and headphone mix controls](c5-mixer-semantics.md)
